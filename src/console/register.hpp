#pragma once

#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../orders/orders.hpp"
#include <optional>

// Первая строка (0) открывает регистрацию, далее идут покупатели в порядке списка.
std::optional<int> chooseSaleCustomer(const std::vector<Customer>& customers);

// Возвращает номер сохранённой покупки либо пустое значение при отмене.
std::optional<Id> registerSale(sqlite3* db, const std::vector<Customer>& customers,
                               const std::vector<CatalogEntry>& catalog, int buyer);
std::optional<Id> chooseReceipt(const std::vector<ReceiptSummary>& receipts);
