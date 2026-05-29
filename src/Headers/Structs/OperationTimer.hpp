#pragma once

#include <chrono>
#include <cstdint>

struct OperationTimer {
    std::chrono::steady_clock::time_point start{ std::chrono::steady_clock::now() };

    [[nodiscard]] std::int64_t ElapsedNanoseconds() const {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - start
        ).count();
    }
};
