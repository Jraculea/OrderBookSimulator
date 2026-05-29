#pragma once

#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>
#include <string_view>
#include <type_traits>

namespace test {

inline int& FailureCount() {
    static int count = 0;

    return count;
}

inline void ReportFailure(std::string_view expression, std::string_view file, int line, std::string_view message = {}) {
    ++FailureCount();

    std::cerr << file << ':' << line << ": FAILED: " << expression;

    if (!message.empty()) {
        std::cerr << " — " << message;
    }

    std::cerr << '\n';
}

inline void Run(std::string_view name, const std::function<void()>& testFn) {
    const int failuresBefore = FailureCount();

    std::cerr << "  " << name << "... ";
    testFn();
    std::cerr << (FailureCount() == failuresBefore ? "OK\n" : "FAILED\n");
}

template<typename T>
std::string ToDebugString(const T& value) {
    if constexpr (std::is_enum_v<T>) {
        return std::to_string(static_cast<std::underlying_type_t<T>>(value));
    } else {
        std::ostringstream stream;
        stream << value;
        
        return stream.str();
    }
}

}

#define TEST_REQUIRE(expression) \
    do { \
        if (!(expression)) { \
            test::ReportFailure(#expression, __FILE__, __LINE__); \
            return; \
        } \
    } while (false)

#define TEST_REQUIRE_EQ(lhs, rhs) \
    do { \
        if ((lhs) != (rhs)) { \
            test::ReportFailure( \
                #lhs " == " #rhs, \
                __FILE__, \
                __LINE__, \
                std::string("expected ") + test::ToDebugString(rhs) + ", got " + test::ToDebugString(lhs) \
            ); \
            return; \
        } \
    } while (false)
