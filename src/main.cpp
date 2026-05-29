#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstddef>
#include <deque>
#include <iostream>
#include <mutex>
#include <shared_mutex>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>

#ifdef _WIN32
#include <io.h>
#include <stdio.h>
#include <windows.h>
#include <signal.h>
#else
#include <csignal>
#endif

#include "Headers/Structs/OperationTimer.hpp"
#include "Headers/DisplayFormat.hpp"
#include "Headers/EventManager.hpp"
#include "Headers/OrderBook.hpp"
#include "Headers/TerminalUtils.hpp"
#include "Headers/Namespaces/SimulatorConstants.hpp"

using namespace SimulatorConstants;

std::atomic<bool> isRunning{ true };
std::atomic<bool> isTakingInput{ false };
std::atomic<OrderId> nextOrderId{ 1 };
std::mutex ioMutex;
std::shared_mutex userOrdersMutex;

std::unordered_set<OrderId> userOrderIds;

void SignalHandler(int signal) {
    if (signal == SIGINT) {
        isRunning.store(false, std::memory_order_release);
    }
}

[[nodiscard]] constexpr std::string ToLowerCase(std::string input) noexcept {
    std::ranges::transform(input, input.begin(), [](char c) {
        if (c >= 'A' && c <= 'Z') {
            return static_cast<char>(c | 0x20);
        }

        return c;
    });

    return input;
}

[[nodiscard]] constexpr std::string_view SideToText(Side side) noexcept {
    return side == Side::Buy ? "BUY" : "SELL";
}

[[nodiscard]] constexpr std::string_view OrderTypeToText(OrderType type) noexcept {
    switch (type) {
        case OrderType::GoodTillCancel:
            return "GTC";
        case OrderType::GoodForDay:
            return "GFD";
        case OrderType::FillAndKill:
            return "FAK";
        case OrderType::FillOrKill:
            return "FOK";
        case OrderType::Market:
            return "MKT";
        default:
            return "UNKNOWN";
    }
}

void RegisterUserOrder(OrderId orderId) {
    std::unique_lock lock(userOrdersMutex);
    
    userOrderIds.insert(orderId);
}

bool IsUserOrder(OrderId orderId) {
    std::shared_lock lock(userOrdersMutex);
    
    return userOrderIds.contains(orderId);
}

void RemoveUserOrder(OrderId orderId) {
    std::scoped_lock lock(userOrdersMutex);

    userOrderIds.erase(orderId);
}

OrderId NextOrderId() {
    return nextOrderId.fetch_add(1, std::memory_order_relaxed);
}

void PrintTopBook(const LevelInfos& bids, const LevelInfos& asks) {
    std::cout << std::format("{}{}{}                   {}{}{}\n", ColorBold, ColorGreen, " BIDS", ColorRed, "ASKS", ColorReset);
    std::cout << std::format("{}{} Price          Qty  {}|{}{}  Price          Qty{}\n", ColorBold, ColorYellow, ColorReset, ColorBold, ColorYellow, ColorReset);

    for (std::size_t i = 0; i < static_cast<std::size_t>(DisplayDepth); ++i) {
        if (i < bids.size()) {
            std::cout << std::format(" {:<11} {:>6}", PriceToText(bids[i].price_), bids[i].quantity_);
        } else {
            std::cout << std::format(" {:<11} {:>6}", "-", "-");
        }

        std::cout << "  | ";

        if (i < asks.size()) {
            std::cout << std::format(" {:<11} {:>6}", PriceToText(asks[i].price_), asks[i].quantity_);
        } else {
            std::cout << std::format(" {:<11} {:>6}", "-", "-");
        }

        std::cout << "\n";
    }
}

void LiveStatusLineLoop(const OrderBook& orderBook) {
    constexpr auto RefreshInterval = std::chrono::milliseconds(1000);

    while (isRunning.load(std::memory_order_acquire)) {
        if (!isTakingInput.load(std::memory_order_acquire)) {
            auto orderInfos = orderBook.GetOrderInfos();
            const auto& bids = orderInfos.GetBids();
            const auto& asks = orderInfos.GetAsks();
            size_t totalOrders = orderBook.Size();

            std::string lastEvent;

            {
                auto recentEvents = EventManager::getInstance().getRecentEvents();
                
                if (!recentEvents.empty()) {
                    lastEvent = recentEvents.front();
                }
            }

            std::scoped_lock lock(ioMutex);

            ClearTerminalScreen();

            std::cout << ColorBold << "\n============== C++ Order Book ==============\n" << ColorReset;
            PrintTopBook(bids, asks);
            std::cout << ColorBold << "===========================================\n" << ColorReset;

            std::cout << std::format(
                "\n{}Commands:{} [{}A{}]dd [{}M{}]odify [{}C{}]ancel [{}Q{}]uit\n",
                ColorBold, ColorReset, ColorGreen, ColorReset, ColorBlue, ColorReset, ColorMagenta, ColorReset, ColorRed, ColorReset
            );

            std::string bestBid = bids.empty() ? "-" : std::format("{} x {}", PriceToText(bids.front().price_), bids.front().quantity_);
            std::string bestAsk = asks.empty() ? "-" : std::format("{} x {}", PriceToText(asks.front().price_), asks.front().quantity_);

            std::cout << std::format(
                "\n{}{}[LIVE]{} Best Bid: {} | Best Ask: {} | Total Orders: {}",
                ColorBold, ColorGreen, ColorReset, bestBid, bestAsk, totalOrders
            );

            if (!lastEvent.empty()) {
                std::cout << " | Last: " << lastEvent << "\n";
            }

            std::cout << std::format("\n{}Market Closes In: {}{} seconds{}\n\n", ColorBold, ColorYellow, orderBook.GetMarketCloseCountdown(), ColorReset);

            std::cout.flush();
        }

        std::this_thread::sleep_for(RefreshInterval);
    }
}

std::string CleanInput(std::string input) {
    std::erase_if(input, [](unsigned char c) { return std::isspace(c); });

    return ToLowerCase(input);
}

std::optional<Side> PromptSide() {
    while (true) {
        std::cout << "Side (buy/sell): ";
        std::string input;
        std::getline(std::cin, input);

        input = CleanInput(std::move(input));
        
        if (input == "buy" || input == "bid") {
            return Side::Buy;
        } else if (input == "sell" || input == "ask") {
            return Side::Sell;
        }

        std::cout << "Invalid side. Please enter 'buy' or 'sell'.\n";
    }
}

std::optional<OrderType> PromptOrderType() {
    while (true) {
        std::cout << "Order Type (gtc/gfd/fak/fok/market): ";
        std::string input;
        std::getline(std::cin, input);

        input = CleanInput(std::move(input));

        if (input == "gtc" || input == "goodtillcancel" || input == "good till cancel") {
            return OrderType::GoodTillCancel;
        } else if (input == "gfd" || input == "goodforday" || input == "good for day") {
            return OrderType::GoodForDay;
        } else if (input == "fak" || input == "fillandkill" || input == "fill and kill") {
            return OrderType::FillAndKill;
        } else if (input == "fok" || input == "fillorkill" || input == "fill or kill") {
            return OrderType::FillOrKill;
        } else if (input == "market" || input == "mkt") {
            return OrderType::Market;
        }

        std::cout << "Invalid type. Please enter 'gtc', 'gfd', 'fak', 'fok', or 'market'.\n";
    }
}

std::optional<Price> PromptPriceCents() {
    while (true) {
        std::cout << "Price (e.g., 100.25): ";
        std::string input;
        std::getline(std::cin, input);
        input = CleanInput(std::move(input));

        if (!input.empty() && input.front() == '-') {
            std::cout << "Price cannot be negative.\n";
            continue;
        }

        size_t dotPos = input.find('.');
        long long dollars = 0;
        long long cents = 0;

        try {
            if (dotPos == std::string::npos) {
                dollars = std::stoll(input);
            } else {
                dollars = std::stoll(input.substr(0, dotPos));

                std::string centsString = input.substr(dotPos + 1);

                if (centsString.empty()) {
                    centsString = "00";
                } else if (centsString.length() == 1) {
                    centsString += "0";
                } else if (centsString.length() > 2) {
                    centsString = centsString.substr(0, 2);
                }

                cents = std::stoll(centsString);
            }

            long long total = (dollars * 100LL) + cents;
            
            return static_cast<Price>(total);
        } catch (...) {
            std::cout << "Invalid price. Please use the format `XX.YY`\n";
        }
    }
}

std::optional<Quantity> PromptQuantity() {
    while (true) {
        std::cout << "Quantity: ";
        std::string input;
        std::getline(std::cin, input);

        input = CleanInput(std::move(input));

        Quantity quantity;
        auto [_, ec] = std::from_chars(input.data(), input.data() + input.size(), quantity);

        if (ec == std::errc{} && quantity >= 1) {
            return quantity;
        }

        std::cout << "Quantity must be greater than or equal to 1.\n";
    }
}

std::optional<OrderId> PromptOrderId() {
    while (true) {
        std::cout << "Order ID: ";
        std::string input;
        std::getline(std::cin, input);

        input = CleanInput(std::move(input));

        OrderId orderId;
        auto [_, ec] = std::from_chars(input.data(), input.data() + input.size(), orderId);

        if (ec == std::errc{}) {
            return orderId;
        }

        std::cout << "Order ID must be a positive number.\n";
    }
}

void AddUserOrder(OrderBook& orderBook) {
    auto side = PromptSide();
    if (!side.has_value()) return;
    
    auto type = PromptOrderType();
    if (!type.has_value()) return;
    
    auto quantity = PromptQuantity();
    if (!quantity.has_value()) return;

    std::optional<Price> price;

    if (type != OrderType::Market) {
        price = PromptPriceCents();

        if (!price.has_value()) {
            isRunning.store(false, std::memory_order_release);
            
            return;
        }
    }

    OperationTimer timer;

    const OrderId orderId = NextOrderId();
    auto order = std::make_shared<Order>(
        *type,
        orderId,
        *side,
        price.value_or(0),
        *quantity
    );

    const auto trades = orderBook.AddOrder(order);
    RegisterUserOrder(orderId);

    std::string priceString = !price ? "" : std::format(" price={}", PriceToText(*price));
    std::string tradeString = FormatTradesSummary(trades);

    std::string event = std::format("USER ADD id={} {} {} qty={}{}{} | Time: {} ns",
        orderId,
        SideToText(*side),
        OrderTypeToText(*type),
        *quantity,
        priceString,
        tradeString,
        timer.ElapsedNanoseconds()
    );

    PushEvent(std::move(event));
}

bool ValidateUserOrder(OrderId orderId, const OrderBook& orderBook, std::string_view action) {
    if (!orderBook.TryGetOrderDetails(orderId)) {
        RemoveUserOrder(orderId);

        std::string event = std::format(
            "USER {} rejected id={} (order no longer exists - already filled/killed)",
            action,
            orderId
        );

        PushEvent(std::move(event));

        return false;
    }

    return true;
}

void ModifyUserOrder(OrderBook& orderBook) {
    auto enteredId = PromptOrderId();

    if (!enteredId.has_value()) {
        isRunning.store(false, std::memory_order_release);
        
        return;
    }
    
    OrderId orderId = *enteredId;

    if (!IsUserOrder(orderId)) {
        PushEvent(std::format("USER MODIFY rejected id={} (not user-owned)", orderId));
        
        return;
    }

    if (!ValidateUserOrder(orderId, orderBook, "MODIFY")) return;

    auto side = PromptSide();
    auto price = PromptPriceCents();
    auto quantity = PromptQuantity();

    if (!side.has_value() || !price.has_value() || !quantity.has_value()) {
        isRunning.store(false, std::memory_order_release);
        
        return;
    }

    OperationTimer timer;

    const auto trades = orderBook.ModifyOrder(OrderModify(orderId, *side, *price, *quantity));

    std::string tradeString = FormatTradesSummary(trades);
    std::string event = std::format("USER MODIFY id={} {} qty={} price={}{} | Time: {} ns", 
        orderId,
        SideToText(*side),
        *quantity,
        PriceToText(*price),
        tradeString,
        timer.ElapsedNanoseconds()
    );
    
    PushEvent(std::move(event));
}

void CancelUserOrder(OrderBook& orderBook) {
    auto enteredId = PromptOrderId();

    if (!enteredId.has_value()) {
        isRunning.store(false, std::memory_order_release);
        
        return;
    }
    
    OrderId orderId = *enteredId;

    if (!IsUserOrder(orderId)) {
        PushEvent(std::format("USER CANCEL rejected id={} (not user-owned)", orderId));
        
        return;
    }

    if (!ValidateUserOrder(orderId, orderBook, "CANCEL")) return;

    OperationTimer timer;

    orderBook.CancelOrder(orderId);
    RemoveUserOrder(orderId);

    PushEvent(std::format("USER CANCEL id={} | Time: {} ns", orderId, timer.ElapsedNanoseconds()));
}

void RandomAdd(OrderBook& orderBook, std::mt19937& random) {
    std::uniform_int_distribution<int> sideDist(0, 1);
    std::uniform_int_distribution<int> typeDist(0, 9);
    std::uniform_int_distribution<Price> priceDist(MinPrice, MaxPrice);
    std::uniform_int_distribution<Quantity> quantityDist(MinQuantity, MaxQuantity);

    const Side side = sideDist(random) == 0 ? Side::Buy : Side::Sell;
    
    OrderType type;

    switch (typeDist(random)) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6:
            type = OrderType::GoodTillCancel;
            break;
        case 7:
            type = OrderType::GoodForDay;
            break;
        case 8:
            type = OrderType::FillAndKill;
            break;
        default:
            type = OrderType::FillOrKill;
            break;
    }
    
    const Price price = priceDist(random);
    const Quantity quantity = quantityDist(random);
    const OrderId id = NextOrderId();

    auto order = std::make_shared<Order>(type, id, side, price, quantity);
    const auto trades = orderBook.AddOrder(order);

    std::string tradeString = FormatTradesSummary(trades);
    std::string event = std::format("RND ADD id={} {} {} qty={} price={}{}",
        id,
        SideToText(side),
        OrderTypeToText(type),
        quantity,
        PriceToText(price),
        tradeString
    );

    PushEvent(std::move(event));
}

void RandomModify(OrderBook& orderBook, std::mt19937& random) {
    const auto orderIds = orderBook.GetActiveOrderIds();

    if (orderIds.empty()) {
        return;
    }

    std::uniform_int_distribution<std::size_t> orderDist(0, orderIds.size() - 1);
    std::uniform_int_distribution<Price> priceShift(-50, 50);
    std::uniform_int_distribution<Quantity> quantityDist(MinQuantity, MaxQuantity);

    const OrderId targetId = orderIds[orderDist(random)];
    
    if (IsUserOrder(targetId)) {
        return;
    }
    
    auto details = orderBook.TryGetOrderDetails(targetId);
    
    if (!details) {
        return;
    }

    const Price newPrice = std::max<Price>(100, details->price_ + priceShift(random));
    const Quantity newQuantity = quantityDist(random);

    const auto trades = orderBook.ModifyOrder(OrderModify(targetId, details->side_, newPrice, newQuantity));
    
    std::string tradeString = FormatTradesSummary(trades);
    std::string event = std::format("RND MODIFY id={} {} qty={} price={}{}",
        targetId,
        SideToText(details->side_),
        newQuantity,
        PriceToText(newPrice),
        tradeString
    );

    PushEvent(std::move(event));
}

void RandomCancelSpecialOrders(OrderBook& orderBook, std::mt19937& random) {
    std::uniform_int_distribution<int> cancelChance(0, 19);

    if (cancelChance(random) != 0) {
        return;
    }

    const auto orderIds = orderBook.GetActiveOrderIds();
    
    if (orderIds.empty()) {
        return;
    }

    std::uniform_int_distribution<std::size_t> orderDist(0, orderIds.size() - 1);
    const OrderId targetId = orderIds[orderDist(random)];

    if (IsUserOrder(targetId)) {
        return;
    }
    
    if (orderBook.TryGetOrderDetails(targetId)) {
        orderBook.CancelOrder(targetId);
        PushEvent(std::format("RND CANCEL SPECIAL id={}", targetId));
    }
}

void SeedBook(OrderBook& orderBook) {
    std::random_device rd;
    std::mt19937 random(rd());

    std::uniform_int_distribution<int> countDist(5, 7);
    std::uniform_int_distribution<int> bidPriceDist(MinPrice, 9500);
    std::uniform_int_distribution<int> askPriceDist(10000, MaxPrice);
    std::uniform_int_distribution<int> quantityDist(MinQuantity, MaxQuantity);
    std::uniform_int_distribution<int> sideDist(0, 1);

    const int bidCount = countDist(random);
    const int askCount = countDist(random);

    auto addSeedOrder = [&](OrderType type, Side side, Price price) {
        auto order = std::make_shared<Order>(type, NextOrderId(), side, price, quantityDist(random));
        
        orderBook.AddOrder(std::move(order));
    };

    for (int i = 0; i < bidCount; ++i) {
        addSeedOrder(OrderType::GoodTillCancel, Side::Buy, bidPriceDist(random));
    }
    for (int i = 0; i < askCount; ++i) {
        addSeedOrder(OrderType::GoodTillCancel, Side::Sell, askPriceDist(random));
    }

    const OrderType specials[] = { OrderType::GoodForDay, OrderType::FillAndKill, OrderType::FillOrKill };

    for (OrderType type : specials) {
        const Side side = sideDist(random) == 0 ? Side::Buy : Side::Sell;
        const Price price = side == Side::Buy ? bidPriceDist(random) : askPriceDist(random);

        addSeedOrder(type, side, price);
    }

    const int currentCount = bidCount + askCount + static_cast<int>(std::size(specials));
    const int remainingOrders = std::max(0, SeedOrderCount - currentCount);
    
    for (int i = 0; i < remainingOrders; ++i) {
        RandomAdd(orderBook, random);
    }

    PushEvent(std::format("Initial seed: {} bids, {} asks, {} special orders",
        bidCount,
        askCount,
        static_cast<int>(std::size(specials)))
    );
}

void RandomMarketLoop(OrderBook& orderBook) {
    std::random_device rd;
    std::mt19937 random(rd());
    std::uniform_int_distribution<int> sleepMsDist(8000, 15000);

    while (isRunning.load(std::memory_order_acquire)) {
        RandomModify(orderBook, random);
        RandomCancelSpecialOrders(orderBook, random);

        std::this_thread::sleep_for(std::chrono::milliseconds(sleepMsDist(random)));
    }
}

void InputLoop(OrderBook& orderBook) {
    while (isRunning.load(std::memory_order_acquire)) {
        {
            std::scoped_lock lock(ioMutex);
            std::cout.flush();
        }

        std::string command;

        if (!std::getline(std::cin, command)) {
            continue;
        }

        command = CleanInput(std::move(command));

        if (command.empty()) {
            continue;
        }

        auto action = static_cast<char>(command[0]);

        auto processAction = [&](auto func) {
            isTakingInput.store(true, std::memory_order_release);
            func(orderBook);
            isTakingInput.store(false, std::memory_order_release);
        };

        switch (action) {
            case 'a':
                processAction(AddUserOrder);
                break;
            case 'm':
                processAction(ModifyUserOrder);
                break;
            case 'c':
                processAction(CancelUserOrder);
                break;
            case 'q':
                isRunning.store(false, std::memory_order_release);
                PushEvent("User requested shutdown");
                break;
            default:
                PushEvent(std::format("Invalid command: {}", command));
                break;
        }
    }
}

static void ConfigureInteractiveTerminal() {
    std::cout.setf(std::ios::unitbuf);
    std::cerr.setf(std::ios::unitbuf);
    
#ifdef _WIN32
    if (_isatty(_fileno(stdout))) {
        const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);

        if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
            DWORD mode = 0;

            if (GetConsoleMode(handle, &mode)) {
                SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
        }
    }
#endif
}

int main() {
    ConfigureInteractiveTerminal();
    signal(SIGINT, SignalHandler);

    OrderBook orderBook;

    SeedBook(orderBook);

    std::jthread liveLineThread(LiveStatusLineLoop, std::ref(orderBook));
    std::jthread randomThread(RandomMarketLoop, std::ref(orderBook));
    std::jthread inputThread(InputLoop, std::ref(orderBook));

    if (inputThread.joinable()) {
        inputThread.join();
    }

    isRunning.store(false, std::memory_order_release);

    if (randomThread.joinable()) {
        randomThread.join();
    }
    if (liveLineThread.joinable()) {
        liveLineThread.join();
    }

    std::cout << "\nSimulation terminated!\n\n";
    
    return 0;
}
