#pragma once

namespace SimulatorConstants {
    static constexpr int DisplayDepth = 10;
    static constexpr Price MinPrice = 9'500;
    static constexpr Price MaxPrice = 10'500;
    static constexpr Quantity MinQuantity = 1;
    static constexpr Quantity MaxQuantity = 200;
    static constexpr int SeedOrderCount = 40;

    static constexpr std::string_view ColorReset = "\033[0m";
    static constexpr std::string_view ColorBold = "\033[1m";
    static constexpr std::string_view ColorRed = "\033[31m";
    static constexpr std::string_view ColorGreen = "\033[32m";
    static constexpr std::string_view ColorYellow = "\033[33m";
    static constexpr std::string_view ColorBlue = "\033[34m";
    static constexpr std::string_view ColorMagenta = "\033[35m";
};
