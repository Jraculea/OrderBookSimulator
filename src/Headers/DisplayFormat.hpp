#pragma once

#include <format>
#include <string>

#include "Trade.hpp"
#include "Usings.hpp"

[[nodiscard]] inline std::string PriceToText(Price cents) {
    return std::format("${}.{:02}", cents / 100, cents % 100);
}

[[nodiscard]] inline std::string FormatTradesSummary(const Trades& trades) {
    if (trades.empty()) {
        return "";
    }

    std::string summary = std::format(" | {} trade(s):", trades.size());

    for (const auto& trade : trades) {
        const auto& bid = trade.GetBidTrade();
        const auto& ask = trade.GetAskTrade();

        summary += std::format(
            " [bid#{} @ {} x{} vs ask#{} @ {} x{}]",
            bid.orderId_,
            PriceToText(bid.price_),
            bid.quantity_,
            ask.orderId_,
            PriceToText(ask.price_),
            ask.quantity_
        );
    }

    return summary;
}
