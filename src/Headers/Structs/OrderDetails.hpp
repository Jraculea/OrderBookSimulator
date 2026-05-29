#pragma once

#include "../Enums/Side.hpp"
#include "../Usings.hpp"

struct OrderDetails {
    Side side_;
    Price price_;
    Quantity quantity_;
};
