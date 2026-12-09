#pragma once

#include "../types.hpp"
#include <string>
#include <optional>
#include <vector>

struct sqlite3;

// Позиция для чека содержит цену продажи в копейках и остатки в момент списания.
struct OrderLine {
    Id variantId;
    std::string model;
    std::string color;
    std::string size;
    Quantity quantity;
    // Цена за одну единицу, скопированная в позицию в момент оформления.
    Money unitPrice;
    // Сколько единиц этого варианта было непосредственно перед продажей.
    Quantity stockBefore;
    Quantity stockAfter;
};

struct Order {
    Id id;
    std::string date;
    std::string customer;
    // Один заказ объединяет все его позиции, даже если покупатель выбрал разные модели.
    std::vector<OrderLine> lines;
};

struct OrderSummary {
    Id id;
    std::string date;
    Money total;
};

struct ReceiptSummary {
    Id id;
    std::string customer;
    std::string date;
    Money total;
};

std::vector<ReceiptSummary> getRecentReceipts(sqlite3* db, int limit = 8);
Id createOrder(sqlite3* db, Id customerId, const std::vector<CartItem>& cart,
               std::optional<Money> expectedTotal = std::nullopt);
Money getOrderTotal(sqlite3* db, Id orderId);
std::vector<OrderSummary> getCustomerOrders(sqlite3* db, Id customerId);
Order getOrder(sqlite3* db, Id orderId);
Money lineTotal(const OrderLine& line);
Money orderTotal(const Order& order);
