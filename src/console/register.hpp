#pragma once

#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../orders/orders.hpp"
#include <optional>

// Возвращает номер сохранённой покупки либо пустое значение при отмене.
std::optional<Id> registerSale(sqlite3* db, const std::vector<Customer>& customers,
                               const std::vector<CatalogEntry>& catalog);
std::optional<Id> chooseReceipt(const std::vector<ReceiptSummary>& receipts);
