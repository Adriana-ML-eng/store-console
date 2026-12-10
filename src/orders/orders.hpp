#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct Store;

struct SavedOrder {
    Id id;
    Id customerId;
    std::string date;
};

struct SavedItem {
    Id orderId;
    Id variantId;
    Quantity quantity;
    Money price;
};

struct OrderSummary {
    Id id;
    std::string date;
    Money total;
    std::string customer;
};

Id createOrder(Store& store, Id customerId, const std::vector<CartItem>& cart, Money expectedTotal);
std::vector<OrderSummary> getCustomerOrders(const Store& store, Id customerId);
std::vector<OrderSummary> getRecentReceipts(const Store& store, int limit);

// Общий расчёт суммы используется при покупке и печати чека.
Money checkedLineTotal(Quantity quantity, Money price);
void addToTotal(Money& total, Money amount);
