#include "Headers/OrderBook.hpp"
#include "Headers/Trade.hpp"

OrderBook::OrderBook(bool enableDaySimulation, int marketDayDurationSeconds)
    : marketDayDurationSeconds_{ marketDayDurationSeconds }
    , ordersPruneThread_(enableDaySimulation
        ? std::jthread([this](std::stop_token st) { PruneGoodForDayOrders(st); })
        : std::jthread{})
{
    marketCloseCountdown_.store(marketDayDurationSeconds_, std::memory_order_release);
}

OrderBook::~OrderBook() {
    if (ordersPruneThread_.joinable()) {
        ordersPruneThread_.request_stop();
        shutdownConditionVariable_.notify_all();
        ordersPruneThread_.join();
    }
}

void OrderBook::PruneGoodForDayOrders(std::stop_token st) {
    while (!st.stop_requested()) {
        marketCloseCountdown_.store(marketDayDurationSeconds_, std::memory_order_release);

        for (int i = 0; i < marketDayDurationSeconds_; ++i) {
            std::unique_lock lock(bookMutex_);
            
            bool stopSignaled = shutdownConditionVariable_.wait_for(
                lock,
                std::chrono::seconds(1),
                [&st] { return st.stop_requested(); }
            );

            if (stopSignaled) return;

            marketCloseCountdown_.fetch_sub(1, std::memory_order_relaxed);
        }

        OrderIds toCancel;

        {
            std::unique_lock lock(bookMutex_);
            if (gfdOrders_.empty()) continue;
            toCancel.assign(gfdOrders_.begin(), gfdOrders_.end());
        }

        if (!toCancel.empty()) {
            CancelOrders(toCancel);
        }
    }
}

Trades OrderBook::AddOrder(OrderPointer order) {
    std::unique_lock lock(bookMutex_);

    return AddOrderInternal(order);
}

bool OrderBook::CanAcceptOrder(const OrderPointer& order, std::optional<OrderId> replaceId) const {
    if (const auto existing = orders_.find(order->GetOrderId()); existing != orders_.end()) {
        if (!replaceId || *replaceId != order->GetOrderId()) {
            return false;
        }
    }

    if (order->GetInitialQuantity() == 0) {
        return false;
    }

    if (order->GetOrderType() == OrderType::Market) {
        if (order->GetSide() == Side::Buy) {
            return !asks_.empty();
        }

        return !bids_.empty();
    }

    if (order->GetOrderType() == OrderType::FillAndKill) {
        return CanMatch(order->GetSide(), order->GetPrice());
    }

    if (order->GetOrderType() == OrderType::FillOrKill) {
        return CanFullyFill(order->GetSide(), order->GetPrice(), order->GetInitialQuantity());
    }

    return true;
}

void OrderBook::CancelUnfilledNonRestingOrder(const OrderPointer& order, OrderType originalType) {
    if (order->IsFilled()) {
        return;
    }

    switch (originalType) {
        case OrderType::Market:
        case OrderType::FillAndKill:
        case OrderType::FillOrKill:
            CancelOrderInternal(order->GetOrderId());
            break;
        default:
            break;
    }
}

Trades OrderBook::AddOrderInternal(OrderPointer order) {
    if (!CanAcceptOrder(order)) {
        return {};
    }

    const OrderType originalType = order->GetOrderType();

    if (order->GetOrderType() == OrderType::Market) {
        if (order->GetSide() == Side::Buy) {
            order->ToGoodTillCancel(asks_.rbegin()->first);
        } else {
            order->ToGoodTillCancel(bids_.rbegin()->first);
        }
    }

    OrderPointers::iterator orderListIterator;

    Price price = order->GetPrice();

    if (order->GetSide() == Side::Buy) {
        auto& bidsList = bids_[price];

        bidsList.push_back(order);

        orderListIterator = std::prev(bidsList.end());
    } else {
        auto& asksList = asks_[price];

        asksList.push_back(order);

        orderListIterator = std::prev(asksList.end());
    }

    orders_.try_emplace(order->GetOrderId(), order, orderListIterator);

    OnOrderAdded(order);

    Trades trades;
    ExecuteMatch(trades);
    CancelUnfilledNonRestingOrder(order, originalType);

    return trades;
}

void OrderBook::ExecuteMatch(Trades& trades) {
    while (!bids_.empty() && !asks_.empty()) {
        auto bidIt = bids_.begin();
        auto askIt = asks_.begin();

        if (bidIt->first < askIt->first) break;

        auto& bidList = bidIt->second;
        auto& askList = askIt->second;

        while (!bidList.empty() && !askList.empty()) {
            const auto& bid = bidList.front();
            const auto& ask = askList.front();

            Quantity matchQty = std::min(bid->GetRemainingQuantity(), ask->GetRemainingQuantity());

            bid->Fill(matchQty);
            ask->Fill(matchQty);

            trades.emplace_back(
                TradeInfo{bid->GetOrderId(), bid->GetPrice(), matchQty},
                TradeInfo{ask->GetOrderId(), ask->GetPrice(), matchQty}
            );

            OnOrderMatched(bid->GetPrice(), matchQty, bid->IsFilled());
            OnOrderMatched(ask->GetPrice(), matchQty, ask->IsFilled());

            if (bid->IsFilled()) {
                orders_.erase(bid->GetOrderId());
                gfdOrders_.erase(bid->GetOrderId());
                bidList.pop_front();
            }
            if (ask->IsFilled()) {
                orders_.erase(ask->GetOrderId());
                gfdOrders_.erase(ask->GetOrderId());
                askList.pop_front();
            }
        }

        if (bidList.empty()) {
            bids_.erase(bidIt);
        }
        if (askList.empty()) {
            asks_.erase(askIt);
        }
    }
}

void OrderBook::CancelOrder(OrderId orderId) {
    std::unique_lock lock(bookMutex_);

    CancelOrderInternal(orderId);
}

void OrderBook::CancelOrders(const OrderIds& orderIds) {
    std::unique_lock lock(bookMutex_);

    for (const auto& orderId : orderIds) {
        CancelOrderInternal(orderId);
    }
}

void OrderBook::CancelOrderInternal(OrderId orderId) {
    auto it = orders_.find(orderId);

    if (it == orders_.end()) return;

    OrderPointer order = it->second.order_;
    Price price = order->GetPrice();

    OnOrderCancelled(order);
    gfdOrders_.erase(orderId);

    if (order->GetSide() == Side::Buy) {
        auto priceIt = bids_.find(price);

        if (priceIt != bids_.end()) {
            priceIt->second.erase(it->second.iterator_);

            if (priceIt->second.empty()) {
                bids_.erase(priceIt);
            }
        }
    } else {
        auto priceIt = asks_.find(price);

        if (priceIt != asks_.end()) {
            priceIt->second.erase(it->second.iterator_);

            if (priceIt->second.empty()) {
                asks_.erase(priceIt);
            }
        }
    }

    orders_.erase(it);
}



void OrderBook::OnOrderAdded(const OrderPointer& order) {    
    UpdateLevelData(order->GetPrice(), order->GetInitialQuantity(), LevelData::Action::Add);

    if (order->GetOrderType() == OrderType::GoodForDay) {
        gfdOrders_.insert(order->GetOrderId());
    }
}

void OrderBook::OnOrderCancelled(const OrderPointer& order) {
    UpdateLevelData(order->GetPrice(), order->GetRemainingQuantity(), LevelData::Action::Remove);
}

void OrderBook::OnOrderMatched(Price price, Quantity quantity, bool isFullyFilled) {
    UpdateLevelData(price, quantity, isFullyFilled ? LevelData::Action::Remove : LevelData::Action::Match);
}

void OrderBook::UpdateLevelData(Price price, Quantity quantity, LevelData::Action action) {
    using enum LevelData::Action;
    
    auto& data = levelData_[price];

    if (action == Add) {
        data.count_++;
        data.quantity_ += quantity;
    } else if (action == Remove) {
        data.count_--;
    }

    if (action == Remove || action == Match) {
        data.quantity_ -= quantity;
    }

    if (data.count_ == 0) {
        levelData_.erase(price);
    }
}

bool OrderBook::CanMatch(Side side, Price price) const {
    if (side == Side::Buy) {
        return !asks_.empty() && price >= asks_.begin()->first;
    }

    return !bids_.empty() && price <= bids_.begin()->first;
}

namespace {

Quantity SumRemainingQuantity(const OrderPointers& orders) {
    Quantity total = 0;

    for (const auto& order : orders) {
        total += order->GetRemainingQuantity();
    }

    return total;
}

} // namespace

bool OrderBook::CanFullyFill(Side side, Price price, Quantity quantity) const {
    if (!CanMatch(side, price)) {
        return false;
    }

    Quantity available = 0;

    if (side == Side::Buy) {
        for (const auto& [lvlPrice, orders] : asks_) {
            if (lvlPrice > price) break;

            available += SumRemainingQuantity(orders);

            if (available >= quantity) return true;
        }
    } else {
        for (const auto& [lvlPrice, orders] : bids_) {
            if (lvlPrice < price) break;

            available += SumRemainingQuantity(orders);

            if (available >= quantity) return true;
        }
    }

    return false;
}

std::optional<OrderDetails> OrderBook::TryGetOrderDetails(OrderId orderId) const {
    std::shared_lock lock(bookMutex_);

    auto it = orders_.find(orderId);

    if (it == orders_.end()) {
        return std::nullopt;
    }
    
    return OrderDetails{
        it->second.order_->GetSide(), 
        it->second.order_->GetPrice(), 
        it->second.order_->GetRemainingQuantity()
    };
}

OrderIds OrderBook::GetActiveOrderIds() const {
    std::shared_lock lock(bookMutex_);

    OrderIds ids;
    ids.reserve(orders_.size());

    for (const auto& [id, _] : orders_) {
        ids.push_back(id);
    }
    
    return ids;
}

OrderBookLevelInfos OrderBook::GetOrderInfos() const {
    std::shared_lock lock(bookMutex_);

    LevelInfos bidInfos;
    LevelInfos askInfos;

    bidInfos.reserve(bids_.size());
    askInfos.reserve(asks_.size());

    for (const auto& [price, orders] : bids_) {
        bidInfos.push_back({ price, SumRemainingQuantity(orders) });
    }
    for (const auto& [price, orders] : asks_) {
        askInfos.push_back({ price, SumRemainingQuantity(orders) });
    }

    return { bidInfos, askInfos };
}

int OrderBook::GetMarketCloseCountdown() const {
    return marketCloseCountdown_.load(std::memory_order_relaxed);
}

std::size_t OrderBook::Size() const {
    std::shared_lock lock(bookMutex_);

    return orders_.size();
}

Trades OrderBook::ModifyOrder(OrderModify orderModify) {
    std::unique_lock lock(bookMutex_);

    const auto it = orders_.find(orderModify.GetOrderId());

    if (it == orders_.end()) {
        return {};
    }

    const OrderType type = it->second.order_->GetOrderType();
    const OrderPointer newOrder = orderModify.ToOrderPointer(type);

    if (!CanAcceptOrder(newOrder, orderModify.GetOrderId())) {
        return {};
    }

    CancelOrderInternal(orderModify.GetOrderId());

    return AddOrderInternal(newOrder);
}
