#pragma once

#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../orders/orders.hpp"
#include <optional>

// Первая строка (0) открывает регистрацию, далее идут покупатели в порядке списка.
std::optional<int> chooseSaleCustomer(const std::vector<Customer>& customers);

struct Sale {
    Id customerId;
    std::vector<CartItem> cart;
    Money total = 0;
};

// Собирает корзину и возвращает её после подтверждения пользователем.
std::optional<Sale> prepareRegisterSale(const std::vector<Customer>& customers,
                                        const std::vector<CatalogEntry>& catalog, int buyer);
std::optional<Id> chooseReceipt(const std::vector<ReceiptSummary>& receipts);
