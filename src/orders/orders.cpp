#include "../shop.hpp"

using namespace std;

namespace {
vector<CartItem> combineCart(const vector<CartItem>& cart) {
    if (cart.empty()) {
        throw invalid_argument("Корзина пуста.");
    }
    vector<CartItem> positions;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw invalid_argument("Укажите номер варианта и положительное количество.");
        }
        // Держим строки по номеру варианта, как в чеке и складском журнале.
        auto row = positions.begin();
        while (row != positions.end() && row->variantId < item.variantId) ++row;
        if (row == positions.end() || row->variantId != item.variantId) {
            positions.insert(row, item);
        } else {
            Quantity& quantity = row->quantity;
            if (item.quantity > numeric_limits<Quantity>::max() - quantity) {
                throw overflow_error("Количество товара слишком велико.");
            }
            quantity += item.quantity;
        }
    }
    return positions;
}

} // namespace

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
Id createOrder(Store& store, Id customerId, const vector<CartItem>& cart, Money expectedTotal) {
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
    if (total != expectedTotal) {
        throw runtime_error("Цена изменилась. Откройте продажу заново для проверки суммы.");
    }
    saveChanges(store, updated);
    return orderId;
}

static Money getOrderTotal(const Store& store, Id orderId) {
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
            orders.push_back({order.id, order.date, getOrderTotal(store, order.id), {}});
        }
    }
    return orders;
}

vector<OrderSummary> getRecentReceipts(const Store& store, int limit) {
    vector<OrderSummary> receipts;
    for (size_t i = store.orders.size(); i > 0; --i) {
        if (limit >= 0 && receipts.size() == static_cast<size_t>(limit)) break;
        const SavedOrder& order = store.orders[i - 1];
        receipts.push_back({order.id, order.date, getOrderTotal(store, order.id),
                            requireCustomer(store, order.customerId).name});
    }
    return receipts;
}
