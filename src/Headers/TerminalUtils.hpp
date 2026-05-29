#pragma once

#include <cstdlib>
#include <iostream>

inline void ClearTerminalScreen() {
#if defined(_WIN32)
    if (std::system("cls") != 0) {
        std::cout << "\033[2J\033[H" << std::flush;
    }
#else
    if (std::system("clear") != 0) {
        std::cout << "\033[2J\033[H" << std::flush;
    }
#endif
}
