#include "orders.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace std;

namespace {
bool byVariantId(const CartItem& first, const CartItem& second) {
    return first.variantId < second.variantId;
}

vector<CartItem> combineCart(const vector<CartItem>& cart) {
    if (cart.empty()) {
        throw invalid_argument("Корзина пуста.");
    }
    vector<CartItem> positions;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw invalid_argument("Укажите номер варианта и положительное количество.");
        }
        // Ищем вариант среди уже добавленных позиций.
        size_t index = 0;
        while (index < positions.size() && positions[index].variantId != item.variantId) {
            ++index;
        }
        if (index == positions.size()) {
            positions.push_back(item);
        } else {
            Quantity& quantity = positions[index].quantity;
            if (item.quantity > numeric_limits<Quantity>::max() - quantity) {
                throw overflow_error("Количество товара слишком велико.");
            }
            quantity += item.quantity;
        }
    }
    // Сохраняем привычный порядок списаний в складском журнале.
    sort(positions.begin(), positions.end(), byVariantId);
    return positions;
}

const Customer& requireCustomer(const Store& store, Id customerId) {
    const Customer* customer = findById(store.customers, customerId);
    if (!customer) throw runtime_error("Покупатель не найден.");
    return *customer;
}

Money checkedLineTotal(Quantity quantity, Money price) {
    if (quantity <= 0 || price <= 0) {
        throw invalid_argument("Цена и количество позиции должны быть больше нуля.");
    }
    if (quantity > numeric_limits<Money>::max() / price) {
        throw overflow_error("Стоимость позиции слишком велика.");
    }
    return quantity * price;
}

void addToTotal(Money& total, Money amount) {
    if (amount > numeric_limits<Money>::max() - total) {
        throw overflow_error("Сумма покупки слишком велика.");
    }
    total += amount;
}
} // namespace

Id createOrder(Store& store, Id customerId, const vector<CartItem>& cart, optional<Money> expectedTotal) {
    const vector<CartItem> positions = combineCart(cart);
    requireCustomer(store, customerId);

    // Если проверка или запись файла завершится ошибкой, исходные данные останутся в store.
    Store updated = store;
    const Id orderId = nextId(updated.orders);
    updated.orders.push_back({orderId, customerId, utcNow()});
    Money total = 0;
    for (const CartItem& item : positions) {
        const Variant* variant = findById(updated.variants, item.variantId);
        if (!variant) throw runtime_error("Вариант товара не найден.");
        updated.items.push_back({orderId, item.variantId, item.quantity, variant->price});
        recordSale(updated, orderId, item.variantId, item.quantity);
        addToTotal(total, checkedLineTotal(item.quantity, variant->price));
    }
    if (expectedTotal && total != *expectedTotal) {
        throw runtime_error("Цена изменилась. Откройте продажу заново для проверки суммы.");
    }
    saveChanges(store, move(updated));
    return orderId;
}

Order getOrder(const Store& store, Id orderId) {
    const SavedOrder* saved = findById(store.orders, orderId);
    if (!saved) throw runtime_error("Покупка не найдена.");

    Order order{orderId, saved->date, requireCustomer(store, saved->customerId).name, {}};
    for (const SavedItem& item : store.items) {
        if (item.orderId != orderId) continue;
        const Variant* variant = findById(store.variants, item.variantId);
        const Product* product = findById(store.products, variant->productId);
        const StockMovement* sale = nullptr;
        for (const StockMovement& movement : store.movements) {
            if (movement.orderId == orderId && movement.variantId == item.variantId) {
                sale = &movement;
                break;
            }
        }
        if (!sale || sale->delta != -item.quantity) {
            throw runtime_error("В журнале отсутствует корректное списание по покупке.");
        }
        order.lines.push_back({variant->id, product->name, variant->color, variant->size,
                               item.quantity, item.price, sale->before, sale->after});
    }
    if (order.lines.empty()) throw runtime_error("Покупка не найдена.");
    return order;
}

Money lineTotal(const OrderLine& line) {
    return checkedLineTotal(line.quantity, line.unitPrice);
}

Money orderTotal(const Order& order) {
    Money total = 0;
    for (const OrderLine& line : order.lines) addToTotal(total, lineTotal(line));
    return total;
}

Money getOrderTotal(const Store& store, Id orderId) {
    Money total = 0;
    for (const SavedItem& item : store.items) {
        if (item.orderId == orderId) addToTotal(total, checkedLineTotal(item.quantity, item.price));
    }
    if (total == 0) throw runtime_error("Покупка не найдена.");
    return total;
}

vector<OrderSummary> getCustomerOrders(const Store& store, Id customerId) {
    requireCustomer(store, customerId);
    vector<OrderSummary> orders;
    for (const SavedOrder& order : store.orders) {
        if (order.customerId == customerId) {
            orders.push_back({order.id, order.date, getOrderTotal(store, order.id)});
        }
    }
    return orders;
}

vector<ReceiptSummary> getRecentReceipts(const Store& store, int limit) {
    vector<ReceiptSummary> receipts;
    for (size_t i = store.orders.size(); i > 0; --i) {
        if (limit >= 0 && receipts.size() == static_cast<size_t>(limit)) break;
        const SavedOrder& order = store.orders[i - 1];
        receipts.push_back({order.id, requireCustomer(store, order.customerId).name, order.date,
                            getOrderTotal(store, order.id)});
    }
    return receipts;
}
