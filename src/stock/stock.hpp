#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

// delta — изменение в штуках; before и after относятся к одной операции склада.
struct StockMovement {
    Id variantId;
    // В результате выборки здесь 0 для прихода и ручного списания.
    Id orderId;
    std::string date;
    // Значение SQLite: receipt, write_off или sale.
    std::string kind;
    // Положительное число для поступления, отрицательное для расхода.
    Quantity delta;
    Quantity before;
    Quantity after;
};

void receiveStock(sqlite3* db, Id variantId, Quantity quantity);
// Приход как часть уже открытой транзакции записи.
void recordReceipt(sqlite3* db, Id variantId, Quantity quantity);
bool writeOffStock(sqlite3* db, Id variantId, Quantity quantity);
Quantity getStock(sqlite3* db, Id variantId);
std::vector<StockMovement> getStockMovements(sqlite3* db, Id variantId = 0);
// Вызывается при записи заказа внутри его транзакции.
void recordSale(sqlite3* db, Id orderId, Id variantId, Quantity quantity);
