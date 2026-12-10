#pragma once

using Id = long long;
using Money = long long; // Копейки.
using Quantity = long long;

struct CartItem {
    // Ключ варианта: сочетание модели, цвета и размера.
    Id variantId;
    // Сколько единиц выбранного варианта покупатель добавил этой строкой.
    Quantity quantity;
};
