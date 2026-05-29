#pragma once

#include <map>
#include <unordered_map>
#include <unordered_set>
#include <thread>
#include <condition_variable>
#include <shared_mutex>
#include <atomic>
#include <optional>

#include "Usings.hpp"
#include "Namespaces/OrderBookConstants.hpp"
#include "Order.hpp"
#include "OrderModify.hpp"
#include "OrderBookLevelInfos.hpp"
#include "Trade.hpp"
#include "Structs/OrderDetails.hpp"

class OrderBook {
    private:
        struct OrderEntry {
            OrderPointer order_{ nullptr };
            OrderPointers::iterator iterator_;
        };
        struct LevelData {
            Quantity quantity_{ 0 };
            Quantity count_{ 0 };

            enum class Action {
                Add,
                Remove,
                Match
            };
        };

        std::map<Price, OrderPointers, std::greater<Price>> bids_;
        std::map<Price, OrderPointers, std::less<Price>> asks_;

        std::unordered_map<OrderId, OrderEntry> orders_;
        std::unordered_map<Price, LevelData> levelData_;
        std::unordered_set<OrderId> gfdOrders_;

        mutable std::shared_mutex bookMutex_;

        std::condition_variable_any shutdownConditionVariable_;
        int marketDayDurationSeconds_{ OrderBookConstants::DailyMarketDuration };
        std::atomic<int> marketCloseCountdown_{ OrderBookConstants::DailyMarketDuration };
        std::jthread ordersPruneThread_;

        Trades AddOrderInternal(OrderPointer order);
        void PruneGoodForDayOrders(std::stop_token st);
        void CancelOrders(const OrderIds& orderIds);
        void CancelOrderInternal(OrderId orderId);
        
        void OnOrderAdded(const OrderPointer& order);
        void OnOrderCancelled(const OrderPointer& order);
        void OnOrderMatched(Price price, Quantity quantity, bool isFullyFilled);
        void UpdateLevelData(Price price, Quantity quantity, LevelData::Action action);

        bool CanAcceptOrder(const OrderPointer& order, std::optional<OrderId> replaceId = std::nullopt) const;
        bool CanFullyFill(Side side, Price price, Quantity quantity) const;
        bool CanMatch(Side side, Price price) const;
        void CancelUnfilledNonRestingOrder(const OrderPointer& order, OrderType originalType);
        void ExecuteMatch(Trades& trades);

    public:
        explicit OrderBook(
            bool enableDaySimulation = true,
            int marketDayDurationSeconds = OrderBookConstants::DailyMarketDuration
        );

        OrderBook(const OrderBook&) = delete;
        OrderBook& operator=(const OrderBook&) = delete;
        OrderBook(OrderBook&&) = delete;
        OrderBook& operator=(OrderBook&&) = delete;
        
        ~OrderBook();

        Trades AddOrder(OrderPointer order);
        void CancelOrder(OrderId orderId);
        Trades ModifyOrder(OrderModify order);

        std::optional<OrderDetails> TryGetOrderDetails(OrderId orderId) const;
        OrderIds GetActiveOrderIds() const;
        std::size_t Size() const;
        OrderBookLevelInfos GetOrderInfos() const;
        int GetMarketCloseCountdown() const;
};
