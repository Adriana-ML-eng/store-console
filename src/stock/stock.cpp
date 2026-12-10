#include "stock.hpp"
#include "../database/database.hpp"

#include <limits>
#include <stdexcept>
#include <utility>

using namespace std;

namespace {
void requireQuantity(Quantity quantity) {
    if (quantity <= 0) throw invalid_argument("Количество должно быть больше нуля.");
}

bool changeStock(Store& store, Id variantId, Quantity delta, const string& kind, Id orderId = 0) {
    for (Variant& variant : store.variants) {
        if (variant.id != variantId) continue;
        const Quantity before = variant.stock;
        if (delta < -before) return false;
        if (delta > numeric_limits<Quantity>::max() - before) throw overflow_error("Остаток слишком велик.");

        const Quantity after = before + delta;
        store.movements.push_back({nextId(store.movements), variantId, orderId, utcNow(),
                                   kind, delta, before, after});
        variant.stock = after;
        return true;
    }
    throw runtime_error("Вариант товара не найден.");
}
}

void receiveStock(Store& store, Id variantId, Quantity quantity) {
    Store updated = store;
    recordReceipt(updated, variantId, quantity);
    saveChanges(store, move(updated));
}

void recordReceipt(Store& store, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    changeStock(store, variantId, quantity, "receipt");
}

bool writeOffStock(Store& store, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    Store updated = store;
    if (!changeStock(updated, variantId, -quantity, "write_off")) return false;
    saveChanges(store, move(updated));
    return true;
}

void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    if (orderId <= 0) throw invalid_argument("Укажите номер покупки.");
    if (!changeStock(store, variantId, -quantity, "sale", orderId)) {
        throw runtime_error("Недостаточно товара для варианта №" + to_string(variantId) +
                            ". В наличии: " + to_string(getStock(store, variantId)) + ".");
    }
}

Quantity getStock(const Store& store, Id variantId) {
    const Variant* variant = findById(store.variants, variantId);
    if (!variant) throw runtime_error("Вариант товара не найден.");
    return variant->stock;
}

vector<StockMovement> getStockMovements(const Store& store, Id variantId) {
    vector<StockMovement> movements;
    for (const StockMovement& movement : store.movements) {
        if (variantId == 0 || movement.variantId == variantId) movements.push_back(movement);
    }
    return movements;
}
