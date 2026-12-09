#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

// delta — изменение в штуках; before и after относятся к одной операции склада.
struct StockMovement {
    Id variantId;
    Id orderId;
    std::string date;
    std::string kind;
    Quantity delta;
    Quantity before;
    Quantity after;
};

bool receiveStock(sqlite3* db, Id variantId, Quantity quantity);
bool writeOffStock(sqlite3* db, Id variantId, Quantity quantity);
Quantity getStock(sqlite3* db, Id variantId);
std::vector<StockMovement> getStockMovements(sqlite3* db, Id variantId = 0);
// Вызывается при записи заказа внутри его транзакции.
void recordSale(sqlite3* db, Id orderId, Id variantId, Quantity quantity);
