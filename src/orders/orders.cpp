#include "orders.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"

#include <sqlite3.h>
#include <limits>
#include <map>
#include <stdexcept>

using namespace std;

namespace {
map<Id, Quantity> combineCart(const vector<CartItem>& cart) {
    if (cart.empty()) {
        throw invalid_argument("Корзина пуста.");
    }
    // Позиция заказа уникальна по варианту, поэтому повторные добавления в корзину складываем.
    map<Id, Quantity> quantities;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw invalid_argument("Укажите номер варианта и положительное количество.");
        }
        // При первом обращении map создаёт количество 0. Ссылка позволяет увеличить сумму прямо в этой записи.
        Quantity& quantity = quantities[item.variantId];
        // Сравниваем с ещё доступным диапазоном до сложения — переполнение нельзя проверять задним числом.
        if (item.quantity > numeric_limits<Quantity>::max() - quantity) {
            throw overflow_error("Количество товара слишком велико.");
        }
        quantity += item.quantity;
    }
    return quantities;
}

// Одинаковая проверка для оформления покупки и просмотра истории по номеру покупателя.
void requireCustomer(sqlite3* db, Id customerId) {
    Statement query(db, "SELECT id FROM customers WHERE id = ?");
    query.bind(1, customerId);
    if (!query.next()) {
        throw runtime_error("Покупатель не найден.");
    }
}
} // namespace

Id createOrder(sqlite3* db, Id customerId, const vector<CartItem>& cart, optional<Money> expectedTotal) {
    const auto quantities = combineCart(cart);
    Transaction transaction(db);
    // Проверяем номер клиента до записи шапки заказа.
    requireCustomer(db, customerId);

    // Сначала получаем общий номер покупки, на который сошлются позиции и склад.
    Statement insertOrder(db, "INSERT INTO orders(customer_id) VALUES (?)");
    insertOrder.bind(1, customerId);
    insertOrder.execute();
    const Id orderId = sqlite3_last_insert_rowid(db);

    // Цена фиксируется при продаже. Если любая позиция не пройдёт проверку,
    // транзакция отменит и заказ, и уже записанные складские движения.
    for (const auto& [variantId, quantity] : quantities) {
        Statement insertLine(db, R"sql(
            INSERT INTO order_items(order_id, variant_id, quantity, unit_price)
            SELECT ?, id, ?, price FROM variants WHERE id = ?
        )sql");
        // Три параметра — номер заказа, количество и номер варианта. Значение price для позиции берёт SELECT.
        insertLine.bind(1, orderId);
        insertLine.bind(2, quantity);
        insertLine.bind(3, variantId);
        insertLine.execute();
        // Теперь позиция существует, и расход может ссылаться на эту пару order_id и variant_id.
        recordSale(db, orderId, variantId, quantity);
    }
    // До фиксации проверяем, что сумма покупки помещается в тип Money.
    const Money total = getOrderTotal(db, orderId);
    if (expectedTotal && total != *expectedTotal) {
        throw runtime_error("Цена изменилась. Откройте продажу заново для проверки суммы.");
    }
    transaction.commit();
    return orderId;
}

// Чек объединяет модель и покупателя с ценой и остатками, записанными именно для этой продажи.
Order getOrder(sqlite3* db, Id orderId) {
    Statement query(db, R"sql(
        SELECT o.created_at, c.name, v.id, p.model, v.color, v.size, i.quantity, i.unit_price,
               m.stock_before, m.stock_after
        FROM orders o
        JOIN customers c ON c.id = o.customer_id
        JOIN order_items i ON i.order_id = o.id
        JOIN variants v ON v.id = i.variant_id
        JOIN products p ON p.id = v.product_id
        JOIN stock_movements m ON m.order_id = i.order_id AND m.variant_id = i.variant_id
        WHERE o.id = ?
        ORDER BY v.id
    )sql");
    query.bind(1, orderId);
    // Отсутствие первой строки означает, что по этому номеру нечего печатать.
    if (!query.next()) {
        throw runtime_error("Покупка не найдена.");
    }
    Order order{orderId, query.text(0), query.text(1), {}};
    // Первая строка уже выбрана выше. do обрабатывает её до перехода к следующей позиции.
    do {
        order.lines.push_back({query.integer(2), query.text(3), query.text(4), query.text(5),
                               query.integer(6), query.integer(7), query.integer(8), query.integer(9)});
    } while (query.next());
    return order;
}

// Проверяем предел до умножения, пока результат ещё точно помещается в Money.
Money lineTotal(const OrderLine& line) {
    if (line.quantity <= 0 || line.unitPrice <= 0) {
        throw invalid_argument("Цена и количество позиции должны быть больше нуля.");
    }
    if (line.quantity > numeric_limits<Money>::max() / line.unitPrice) {
        throw overflow_error("Стоимость позиции слишком велика.");
    }
    return line.quantity * line.unitPrice;
}

// Даже если каждая позиция помещается в Money, их общая сумма может превысить предел.
Money orderTotal(const Order& order) {
    Money total = 0;
    // Например, для двух пар по 35050 копеек lineTotal вернёт 70100. Такую сумму прибавляем один раз.
    for (const OrderLine& line : order.lines) {
        const Money amount = lineTotal(line);
        if (amount > numeric_limits<Money>::max() - total) {
            throw overflow_error("Сумма покупки слишком велика.");
        }
        total += amount;
    }
    return total;
}

Money getOrderTotal(sqlite3* db, Id orderId) {
    // getOrder восстанавливает позиции по ID, затем orderTotal считает итог по их сохранённым ценам.
    return orderTotal(getOrder(db, orderId));
}

// У зарегистрированного покупателя список может быть пуст, если покупок ещё не было.
vector<OrderSummary> getCustomerOrders(sqlite3* db, Id customerId) {
    requireCustomer(db, customerId);
    // createOrder проверяет произведения и сумму в копейках до фиксации заказа.
    Statement query(db, R"sql(
        SELECT o.id, o.created_at, SUM(i.quantity * i.unit_price)
        FROM orders o
        JOIN order_items i ON i.order_id = o.id
        WHERE o.customer_id = ?
        GROUP BY o.id, o.created_at
        ORDER BY o.id
    )sql");
    query.bind(1, customerId);
    vector<OrderSummary> orders;
    while (query.next()) {
        orders.push_back({query.integer(0), query.text(1), query.integer(2)});
    }
    return orders;
}

vector<ReceiptSummary> getRecentReceipts(sqlite3* db, int limit) {
    Statement query(db, R"sql(
        SELECT o.id, c.name, o.created_at, SUM(i.quantity * i.unit_price)
        FROM (SELECT id, customer_id, created_at FROM orders ORDER BY id DESC LIMIT ?) o
        JOIN customers c ON c.id = o.customer_id
        JOIN order_items i ON i.order_id = o.id
        GROUP BY o.id, c.name, o.created_at
        ORDER BY o.id DESC
    )sql");
    query.bind(1, limit);
    vector<ReceiptSummary> receipts;
    while (query.next()) {
        receipts.push_back({query.integer(0), query.text(1), query.text(2), query.integer(3)});
    }
    return receipts;
}
