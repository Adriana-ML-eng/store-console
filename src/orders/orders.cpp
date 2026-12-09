#include "orders.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"

#include <sqlite3.h>
#include <limits>
#include <map>
#include <stdexcept>

namespace {
std::map<Id, Quantity> combineCart(const std::vector<CartItem>& cart) {
    if (cart.empty()) {
        throw std::invalid_argument("Корзина пуста.");
    }
    std::map<Id, Quantity> quantities;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw std::invalid_argument("Укажите номер варианта и положительное количество.");
        }
        Quantity& quantity = quantities[item.variantId];
        if (item.quantity > std::numeric_limits<Quantity>::max() - quantity) {
            throw std::overflow_error("Количество товара слишком велико.");
        }
        quantity += item.quantity;
    }
    return quantities;
}

void requireCustomer(sqlite3* db, Id customerId) {
    Statement query(db, "SELECT id FROM customers WHERE id = ?");
    query.bind(1, customerId);
    if (!query.next()) {
        throw std::runtime_error("Покупатель не найден.");
    }
}
} // namespace

Id createOrder(sqlite3* db, Id customerId, const std::vector<CartItem>& cart) {
    const auto quantities = combineCart(cart);
    Transaction transaction(db);
    requireCustomer(db, customerId);

    Order order{};
    for (const auto& [variantId, quantity] : quantities) {
        Statement query(db, "SELECT price, stock FROM variants WHERE id = ?");
        query.bind(1, variantId);
        if (!query.next()) {
            throw std::runtime_error("Вариант №" + std::to_string(variantId) + " не найден.");
        }
        const Quantity stock = query.integer(1);
        if (quantity > stock) {
            throw std::runtime_error("Недостаточно товара для варианта №" + std::to_string(variantId) +
                                     ". В наличии: " + std::to_string(stock) + ".");
        }
        order.lines.push_back({variantId, {}, {}, {}, quantity, query.integer(0), stock, stock - quantity});
    }
    orderTotal(order);

    Statement insertOrder(db, "INSERT INTO orders(customer_id) VALUES (?)");
    insertOrder.bind(1, customerId);
    insertOrder.execute();
    const Id orderId = sqlite3_last_insert_rowid(db);

    for (const OrderLine& line : order.lines) {
        Statement insertLine(db, R"sql(
            INSERT INTO order_items(order_id, variant_id, quantity, unit_price) VALUES (?, ?, ?, ?)
        )sql");
        insertLine.bind(1, orderId);
        insertLine.bind(2, line.variantId);
        insertLine.bind(3, line.quantity);
        insertLine.bind(4, line.unitPrice);
        insertLine.execute();
        recordSale(db, orderId, line.variantId, line.quantity);
    }
    transaction.commit();
    return orderId;
}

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
    if (!query.next()) {
        throw std::runtime_error("Покупка не найдена.");
    }
    Order order{orderId, query.text(0), query.text(1), {}};
    do {
        order.lines.push_back({query.integer(2), query.text(3), query.text(4), query.text(5),
                               query.integer(6), query.integer(7), query.integer(8), query.integer(9)});
    } while (query.next());
    return order;
}

Money lineTotal(const OrderLine& line) {
    if (line.quantity <= 0 || line.unitPrice <= 0) {
        throw std::invalid_argument("Цена и количество позиции должны быть больше нуля.");
    }
    if (line.quantity > std::numeric_limits<Money>::max() / line.unitPrice) {
        throw std::overflow_error("Стоимость позиции слишком велика.");
    }
    return line.quantity * line.unitPrice;
}

Money orderTotal(const Order& order) {
    Money total = 0;
    for (const OrderLine& line : order.lines) {
        const Money amount = lineTotal(line);
        if (amount > std::numeric_limits<Money>::max() - total) {
            throw std::overflow_error("Сумма покупки слишком велика.");
        }
        total += amount;
    }
    return total;
}

Money getOrderTotal(sqlite3* db, Id orderId) {
    return orderTotal(getOrder(db, orderId));
}

std::vector<Id> getCustomerOrders(sqlite3* db, Id customerId) {
    requireCustomer(db, customerId);
    Statement query(db, "SELECT id FROM orders WHERE customer_id = ? ORDER BY id");
    query.bind(1, customerId);
    std::vector<Id> orders;
    while (query.next()) {
        orders.push_back(query.integer(0));
    }
    return orders;
}
