#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct Store;

// delta — изменение в штуках; before и after относятся к одной операции склада.
struct StockMovement {
    Id id;
    Id variantId;
    // Здесь 0 для прихода и ручного списания.
    Id orderId;
    std::string date;
    // Вид движения: receipt, write_off или sale.
    std::string kind;
    // Положительное число для поступления, отрицательное для расхода.
    Quantity delta;
    Quantity before;
    Quantity after;
};

void receiveStock(Store& store, Id variantId, Quantity quantity);
// Добавляет приход в состояние, подготовленное к сохранению.
void recordReceipt(Store& store, Id variantId, Quantity quantity);
bool writeOffStock(Store& store, Id variantId, Quantity quantity);
Quantity getStock(const Store& store, Id variantId);
std::vector<StockMovement> getStockMovements(const Store& store, Id variantId = 0);
// Списывает товар в копии данных заказа перед её сохранением.
void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity);
