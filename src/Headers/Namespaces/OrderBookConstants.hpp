#pragma once

#include <limits>

#include "../Usings.hpp"

namespace OrderBookConstants {
    inline constexpr Price InvalidPrice = std::numeric_limits<Price>::min();
    static constexpr int DailyMarketDuration = 30;
};
