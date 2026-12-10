#pragma once

#include <cstdint>

// Номер записи. У каждого списка своя нумерация.
using Id = std::int64_t;
using Money = std::int64_t; // Копейки.
using Quantity = std::int64_t;

// Корзина передаёт номер варианта и количество. Цену модуль заказов возьмёт из каталога.
struct CartItem {
    // Ключ варианта: сочетание модели, цвета и размера.
    Id variantId;
    // Сколько единиц выбранного варианта покупатель добавил этой строкой.
    Quantity quantity;
};
