#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

// Позиция для чека содержит цену продажи в копейках и остатки в момент списания.
struct OrderLine {
    Id variantId;
    std::string model;
    std::string color;
    std::string size;
    Quantity quantity;
    Money unitPrice;
    Quantity stockBefore;
    Quantity stockAfter;
};

struct Order {
    Id id;
    std::string date;
    std::string customer;
    std::vector<OrderLine> lines;
};

Id createOrder(sqlite3* db, Id customerId, const std::vector<CartItem>& cart);
Money getOrderTotal(sqlite3* db, Id orderId);
std::vector<Id> getCustomerOrders(sqlite3* db, Id customerId);
Order getOrder(sqlite3* db, Id orderId);
Money lineTotal(const OrderLine& line);
Money orderTotal(const Order& order);
