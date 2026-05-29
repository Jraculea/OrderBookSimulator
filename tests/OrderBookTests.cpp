#include <chrono>
#include <format>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

#include "Headers/OrderBook.hpp"
#include "TestFramework.hpp"

namespace testFunctions {

OrderId NextOrderId = 1;

OrderPointer MakeOrder(OrderType type, Side side, Price price, Quantity quantity, OrderId id = 0) {
    if (id == 0) {
        id = NextOrderId++;
    }

    return std::make_shared<Order>(type, id, side, price, quantity);
}

OrderPointer MakeGtc(Side side, Price price, Quantity quantity, OrderId id = 0) {
    return MakeOrder(OrderType::GoodTillCancel, side, price, quantity, id);
}

OrderPointer MakeGfd(Side side, Price price, Quantity quantity, OrderId id = 0) {
    return MakeOrder(OrderType::GoodForDay, side, price, quantity, id);
}

OrderPointer MakeFak(Side side, Price price, Quantity quantity, OrderId id = 0) {
    return MakeOrder(OrderType::FillAndKill, side, price, quantity, id);
}

OrderPointer MakeFok(Side side, Price price, Quantity quantity, OrderId id = 0) {
    return MakeOrder(OrderType::FillOrKill, side, price, quantity, id);
}

OrderPointer MakeMarket(Side side, Quantity quantity, OrderId id = 0) {
    return MakeOrder(OrderType::Market, side, 0, quantity, id);
}

Quantity BidLevelQuantity(const OrderBook& book, Price price) {
    const auto orderInfos = book.GetOrderInfos();

    for (const auto& level : orderInfos.GetBids()) {
        if (level.price_ == price) {
            return level.quantity_;
        }
    }

    return 0;
}

Quantity AskLevelQuantity(const OrderBook& book, Price price) {
    const auto orderInfos = book.GetOrderInfos();

    for (const auto& level : orderInfos.GetAsks()) {
        if (level.price_ == price) {
            return level.quantity_;
        }
    }

    return 0;
}

void ResetIds() {
    NextOrderId = 1;
}

}

// --- Market ---

void TestMarketBuyRejectedWithEmptyAsks() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Buy, 5, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
}

void TestMarketSellRejectedWithEmptyBids() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 1));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Sell, 5, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
}

void TestMarketBuyPartialFillDoesNotRest() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 4, 1));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Buy, 10, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().quantity_, 4u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
    TEST_REQUIRE(!book.TryGetOrderDetails(2).has_value());
}

void TestMarketSellPartialFillDoesNotRest() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 6, 1));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Sell, 20, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().quantity_, 6u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestMarketBuyUsesBestAskPrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'050, 5, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 5, 2));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Buy, 5, 3));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().orderId_, 2u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().price_, 10'000);
}

void TestMarketSellUsesBestBidPrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 9'950, 5, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 5, 2));

    const auto trades = book.AddOrder(testFunctions::MakeMarket(Side::Sell, 5, 3));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().orderId_, 2u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().price_, 10'000);
}

// --- Good Till Cancel ---

void TestAddGtcBidRestsOnBook() {
    OrderBook book(false);
    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 50, 1));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 50u);

    const auto details = book.TryGetOrderDetails(1);
    TEST_REQUIRE(details.has_value());
    TEST_REQUIRE_EQ(details->side_, Side::Buy);
    TEST_REQUIRE_EQ(details->price_, 10'000);
    TEST_REQUIRE_EQ(details->quantity_, 50u);
}

void TestAddGtcAskRestsOnBook() {
    OrderBook book(false);
    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 25, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'100), 25u);
}

void TestDuplicateOrderIdRejected() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 42));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 42));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE(book.TryGetOrderDetails(42)->side_ == Side::Buy);
}

void TestNoMatchWhenBidBelowAsk() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 9'900, 10, 1));
    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 2u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 9'900), 10u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'100), 10u);
}

void TestFullMatchSingleTrade() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 20, 1));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 20, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().orderId_, 2u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().orderId_, 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().quantity_, 20u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().quantity_, 20u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestPartialMatchLeavesRemainderOnBothSides() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 30, 1));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().quantity_, 10u);
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'000), 20u);
    TEST_REQUIRE(!book.TryGetOrderDetails(2).has_value());
    TEST_REQUIRE(book.TryGetOrderDetails(1).has_value());
}

void TestCrossSpreadMatching() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 15, 1));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'050, 15, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().price_, 10'000);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestPriceTimePrioritySameLevel() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 2));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 15, 3));

    TEST_REQUIRE_EQ(trades.size(), 2u);
    TEST_REQUIRE_EQ(trades[0].GetBidTrade().orderId_, 1u);
    TEST_REQUIRE_EQ(trades[0].GetBidTrade().quantity_, 10u);
    TEST_REQUIRE_EQ(trades[1].GetBidTrade().orderId_, 2u);
    TEST_REQUIRE_EQ(trades[1].GetBidTrade().quantity_, 5u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 5u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'000), 0u);
}

void TestMultiLevelMatchConsumesBestPricesFirst() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 10, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'050, 10, 2));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'050, 15, 3));

    TEST_REQUIRE_EQ(trades.size(), 2u);
    TEST_REQUIRE_EQ(trades[0].GetAskTrade().price_, 10'000);
    TEST_REQUIRE_EQ(trades[0].GetAskTrade().quantity_, 10u);
    TEST_REQUIRE_EQ(trades[1].GetAskTrade().price_, 10'050);
    TEST_REQUIRE_EQ(trades[1].GetAskTrade().quantity_, 5u);
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'050), 5u);
}

// --- Good For Day ---

void TestGfdOrderRestsUntilCancelled() {
    OrderBook book(false);
    const auto trades = book.AddOrder(testFunctions::MakeGfd(Side::Buy, 10'000, 12, 1));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE(book.TryGetOrderDetails(1).has_value());

    book.CancelOrder(1);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestGfdOrdersExpireAfterMarketDay() {
    {
        OrderBook book(true, 1);
        book.AddOrder(testFunctions::MakeGfd(Side::Buy, 10'000, 12, 1));
        book.AddOrder(testFunctions::MakeGtc(Side::Buy, 9'900, 5, 2));

        TEST_REQUIRE_EQ(book.Size(), 2u);

        std::this_thread::sleep_for(std::chrono::milliseconds(2'500));

        TEST_REQUIRE_EQ(book.Size(), 1u);
        TEST_REQUIRE(!book.TryGetOrderDetails(1).has_value());
        TEST_REQUIRE(book.TryGetOrderDetails(2).has_value());
    }
}

void TestGtcSurvivesMarketDayWhileGfdRemoved() {
    {
        OrderBook book(true, 1);
        book.AddOrder(testFunctions::MakeGfd(Side::Sell, 10'100, 8, 1));
        book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'150, 8, 2));

        std::this_thread::sleep_for(std::chrono::milliseconds(2'500));

        TEST_REQUIRE_EQ(book.Size(), 1u);
        TEST_REQUIRE(book.TryGetOrderDetails(2).has_value());
    }
}

// --- Fill Or Kill ---

void TestFokRejectedWhenInsufficientLiquidity() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 5, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFok(Side::Buy, 10'000, 10, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE(!book.TryGetOrderDetails(2).has_value());
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'000), 5u);
}

void TestFokAcceptedWhenExactLiquidity() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 10, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFok(Side::Buy, 10'000, 10, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestFokMatchesAcrossMultipleLevels() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 4, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'050, 6, 2));

    const auto trades = book.AddOrder(testFunctions::MakeFok(Side::Buy, 10'050, 10, 3));

    TEST_REQUIRE_EQ(trades.size(), 2u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestFokRejectedWhenNoCrossingPrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 100, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFok(Side::Buy, 10'000, 1, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
}

// --- Fill And Kill ---

void TestFakRejectedWhenNoMatch() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFak(Side::Buy, 10'000, 5, 2));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE(!book.TryGetOrderDetails(2).has_value());
}

void TestFakPartialFillThenCancelsRemainder() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 5, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFak(Side::Buy, 10'000, 20, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetBidTrade().quantity_, 5u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
    TEST_REQUIRE(!book.TryGetOrderDetails(2).has_value());
}

void TestFakFullFill() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 8, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFak(Side::Buy, 10'000, 8, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestFakSellSidePartialFill() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 3, 1));

    const auto trades = book.AddOrder(testFunctions::MakeFak(Side::Sell, 10'000, 10, 2));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(trades.front().GetAskTrade().quantity_, 3u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

// --- Modify ---

void TestModifyChangesPriceAndQuantity() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));

    const auto trades = book.ModifyOrder(OrderModify(1, Side::Buy, 9'950, 25));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 0u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 9'950), 25u);

    const auto details = book.TryGetOrderDetails(1);
    TEST_REQUIRE(details.has_value());
    TEST_REQUIRE_EQ(details->price_, 9'950);
    TEST_REQUIRE_EQ(details->quantity_, 25u);
}

void TestModifyNonExistentOrderReturnsEmpty() {
    OrderBook book(false);

    const auto trades = book.ModifyOrder(OrderModify(404, Side::Buy, 10'000, 1));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestModifyCanTriggerMatch() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 9'900, 10, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 2));

    const auto trades = book.ModifyOrder(OrderModify(1, Side::Buy, 10'100, 10));

    TEST_REQUIRE_EQ(trades.size(), 1u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

void TestModifyRejectedWithZeroQuantityPreservesOriginalOrder() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));

    const auto trades = book.ModifyOrder(OrderModify(1, Side::Buy, 10'000, 0));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE(book.TryGetOrderDetails(1).has_value());
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 10u);
}

void TestModifyChangesSideAndPrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 20, 1));

    const auto trades = book.ModifyOrder(OrderModify(1, Side::Buy, 500, 10));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 500), 10u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'100), 0u);

    const auto details = book.TryGetOrderDetails(1);
    TEST_REQUIRE(details.has_value());
    TEST_REQUIRE_EQ(details->side_, Side::Buy);
    TEST_REQUIRE_EQ(details->price_, 500);
    TEST_REQUIRE_EQ(details->quantity_, 10u);

    const auto infos = book.GetOrderInfos();
    TEST_REQUIRE(!infos.GetBids().empty());
    TEST_REQUIRE(infos.GetAsks().empty());
}

void TestModifyPartiallyFilledOrderChangesPrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 30, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 2));

    const auto trades = book.ModifyOrder(OrderModify(1, Side::Sell, 10'050, 15));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE(book.TryGetOrderDetails(1).has_value());
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'000), 0u);
    TEST_REQUIRE_EQ(testFunctions::AskLevelQuantity(book, 10'050), 15u);
}

void TestAddOrderWithZeroQuantityRejected() {
    OrderBook book(false);

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 0, 1));

    TEST_REQUIRE(trades.empty());
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

// --- Cancel ---

void TestCancelRemovesOrderAndUpdatesLevels() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 40, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 20, 2));

    book.CancelOrder(1);

    TEST_REQUIRE_EQ(book.Size(), 1u);
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 20u);
    TEST_REQUIRE(!book.TryGetOrderDetails(1).has_value());
}

void TestCancelNonExistentOrderIsNoOp() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));

    book.CancelOrder(999);

    TEST_REQUIRE_EQ(book.Size(), 1u);
}

void TestCancelAskRemovesEmptyPriceLevel() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 10, 1));

    book.CancelOrder(1);

    TEST_REQUIRE_EQ(book.Size(), 0u);
    TEST_REQUIRE(book.GetOrderInfos().GetAsks().empty());
}

// --- Queries ---

void TestGetActiveOrderIds() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 1, 10));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 1, 20));

    const auto ids = book.GetActiveOrderIds();

    TEST_REQUIRE_EQ(ids.size(), 2u);
    TEST_REQUIRE((ids[0] == 10 || ids[0] == 20));
    TEST_REQUIRE((ids[1] == 10 || ids[1] == 20));
}

void TestGetOrderInfosAggregatesLevelQuantity() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 15, 2));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'100, 7, 3));

    const auto infos = book.GetOrderInfos();

    TEST_REQUIRE_EQ(infos.GetBids().size(), 1u);
    TEST_REQUIRE_EQ(infos.GetAsks().size(), 1u);
    TEST_REQUIRE_EQ(infos.GetBids().front().quantity_, 25u);
    TEST_REQUIRE_EQ(infos.GetAsks().front().quantity_, 7u);
}

void TestTryGetOrderDetailsReturnsNulloptForMissingOrder() {
    OrderBook book(false);

    TEST_REQUIRE(!book.TryGetOrderDetails(123).has_value());
}

// --- Edge Cases ---

void TestZeroQuantityModifyDoesNotDestroyOrder() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));

    book.ModifyOrder(OrderModify(1, Side::Buy, 10'000, 0));

    TEST_REQUIRE(book.TryGetOrderDetails(1).has_value());
    TEST_REQUIRE_EQ(testFunctions::BidLevelQuantity(book, 10'000), 10u);
}

void TestMatchingRemovesFullyFilledOrdersFromActiveIds() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 10, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 10, 2));

    const auto ids = book.GetActiveOrderIds();
    TEST_REQUIRE(ids.empty());
}

void TestAggressiveBuyMatchesMultipleSellersAtSamePrice() {
    OrderBook book(false);
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 5, 1));
    book.AddOrder(testFunctions::MakeGtc(Side::Sell, 10'000, 7, 2));

    const auto trades = book.AddOrder(testFunctions::MakeGtc(Side::Buy, 10'000, 12, 3));

    TEST_REQUIRE_EQ(trades.size(), 2u);
    TEST_REQUIRE_EQ(trades[0].GetAskTrade().orderId_, 1u);
    TEST_REQUIRE_EQ(trades[1].GetAskTrade().orderId_, 2u);
    TEST_REQUIRE_EQ(book.Size(), 0u);
}

int main() {
    testFunctions::ResetIds();

    std::cerr << "OrderBook unit tests\n";

    test::Run("MarketBuyRejectedWithEmptyAsks", TestMarketBuyRejectedWithEmptyAsks);
    test::Run("MarketSellRejectedWithEmptyBids", TestMarketSellRejectedWithEmptyBids);
    test::Run("MarketBuyPartialFillDoesNotRest", TestMarketBuyPartialFillDoesNotRest);
    test::Run("MarketSellPartialFillDoesNotRest", TestMarketSellPartialFillDoesNotRest);
    test::Run("MarketBuyUsesBestAskPrice", TestMarketBuyUsesBestAskPrice);
    test::Run("MarketSellUsesBestBidPrice", TestMarketSellUsesBestBidPrice);

    test::Run("AddGtcBidRestsOnBook", TestAddGtcBidRestsOnBook);
    test::Run("AddGtcAskRestsOnBook", TestAddGtcAskRestsOnBook);
    test::Run("DuplicateOrderIdRejected", TestDuplicateOrderIdRejected);
    test::Run("NoMatchWhenBidBelowAsk", TestNoMatchWhenBidBelowAsk);
    test::Run("FullMatchSingleTrade", TestFullMatchSingleTrade);
    test::Run("PartialMatchLeavesRemainderOnBothSides", TestPartialMatchLeavesRemainderOnBothSides);
    test::Run("CrossSpreadMatching", TestCrossSpreadMatching);
    test::Run("PriceTimePrioritySameLevel", TestPriceTimePrioritySameLevel);
    test::Run("MultiLevelMatchConsumesBestPricesFirst", TestMultiLevelMatchConsumesBestPricesFirst);

    test::Run("GfdOrderRestsUntilCancelled", TestGfdOrderRestsUntilCancelled);
    test::Run("GfdOrdersExpireAfterMarketDay", TestGfdOrdersExpireAfterMarketDay);
    test::Run("GtcSurvivesMarketDayWhileGfdRemoved", TestGtcSurvivesMarketDayWhileGfdRemoved);

    test::Run("FokRejectedWhenInsufficientLiquidity", TestFokRejectedWhenInsufficientLiquidity);
    test::Run("FokAcceptedWhenExactLiquidity", TestFokAcceptedWhenExactLiquidity);
    test::Run("FokMatchesAcrossMultipleLevels", TestFokMatchesAcrossMultipleLevels);
    test::Run("FokRejectedWhenNoCrossingPrice", TestFokRejectedWhenNoCrossingPrice);

    test::Run("FakRejectedWhenNoMatch", TestFakRejectedWhenNoMatch);
    test::Run("FakPartialFillThenCancelsRemainder", TestFakPartialFillThenCancelsRemainder);
    test::Run("FakFullFill", TestFakFullFill);
    test::Run("FakSellSidePartialFill", TestFakSellSidePartialFill);

    test::Run("ModifyChangesPriceAndQuantity", TestModifyChangesPriceAndQuantity);
    test::Run("ModifyNonExistentOrderReturnsEmpty", TestModifyNonExistentOrderReturnsEmpty);
    test::Run("ModifyCanTriggerMatch", TestModifyCanTriggerMatch);
    test::Run("ModifyRejectedWithZeroQuantityPreservesOriginalOrder", TestModifyRejectedWithZeroQuantityPreservesOriginalOrder);
    test::Run("ModifyChangesSideAndPrice", TestModifyChangesSideAndPrice);
    test::Run("ModifyPartiallyFilledOrderChangesPrice", TestModifyPartiallyFilledOrderChangesPrice);
    test::Run("AddOrderWithZeroQuantityRejected", TestAddOrderWithZeroQuantityRejected);

    test::Run("CancelRemovesOrderAndUpdatesLevels", TestCancelRemovesOrderAndUpdatesLevels);
    test::Run("CancelNonExistentOrderIsNoOp", TestCancelNonExistentOrderIsNoOp);
    test::Run("CancelAskRemovesEmptyPriceLevel", TestCancelAskRemovesEmptyPriceLevel);

    test::Run("GetActiveOrderIds", TestGetActiveOrderIds);
    test::Run("GetOrderInfosAggregatesLevelQuantity", TestGetOrderInfosAggregatesLevelQuantity);
    test::Run("TryGetOrderDetailsReturnsNulloptForMissingOrder", TestTryGetOrderDetailsReturnsNulloptForMissingOrder);

    test::Run("ZeroQuantityModifyDoesNotDestroyOrder", TestZeroQuantityModifyDoesNotDestroyOrder);
    test::Run("MatchingRemovesFullyFilledOrdersFromActiveIds", TestMatchingRemovesFullyFilledOrdersFromActiveIds);
    test::Run("AggressiveBuyMatchesMultipleSellersAtSamePrice", TestAggressiveBuyMatchesMultipleSellersAtSamePrice);

    const int failures = test::FailureCount();
    std::cerr << std::format("\n{} failure(s)\n", failures);

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
