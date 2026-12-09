#pragma once

#include <cstdint>

using Id = std::int64_t;
using Money = std::int64_t; // Копейки.
using Quantity = std::int64_t;

struct CartItem {
    Id variantId;
    Quantity quantity;
};
