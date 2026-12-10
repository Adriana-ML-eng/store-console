#include "stock.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>
#include <limits>
#include <stdexcept>

using namespace std;

namespace {
// Пользователь указывает число единиц, а направление движения задаёт операция.
void requireQuantity(Quantity quantity) {
    if (quantity <= 0) {
        throw invalid_argument("Количество должно быть больше нуля.");
    }
}

bool changeStock(sqlite3* db, Id variantId, Quantity delta, const string& kind,
                 Id orderId = 0) {
    // Проверяем границы до сложения, чтобы избежать отрицательного остатка и переполнения.
    const Quantity before = getStock(db, variantId);
    // При остатке 8 расход −9 отклоняется здесь, до изменения базы. Расход −8 допустим.
    if (delta < -before) {
        return false;
    }
    if (delta > numeric_limits<Quantity>::max() - before) {
        throw overflow_error("Остаток слишком велик.");
    }
    // Например, при before = 10 и delta = −2 получаем after = 8. Эти три числа останутся в журнале.
    const Quantity after = before + delta;

    // Остаток и запись журнала меняются в одной транзакции.
    Statement update(db, "UPDATE variants SET stock = ? WHERE id = ?");
    // Первый параметр UPDATE — новый остаток, второй ограничивает изменение одним вариантом.
    update.bind(1, after);
    update.bind(2, variantId);
    update.execute();

    // NULLIF сохраняет пустую ссылку на заказ для прихода и ручного списания.
    Statement insert(db, R"sql(
        INSERT INTO stock_movements(variant_id, order_id, kind, delta, stock_before, stock_after)
        VALUES (?, NULLIF(?, 0), ?, ?, ?, ?)
    )sql");
    insert.bind(1, variantId);
    insert.bind(2, orderId);
    // В журнал записываем причину движения и его знак. Позже по этим полям можно отличить продажу от списания.
    insert.bind(3, kind);
    insert.bind(4, delta);
    insert.bind(5, before);
    insert.bind(6, after);
    insert.execute();
    return true;
}
} // namespace

// Приход одновременно пополняет вариант и оставляет запись в журнале.
void receiveStock(sqlite3* db, Id variantId, Quantity quantity) {
    Transaction transaction(db);
    recordReceipt(db, variantId, quantity);
    transaction.commit();
}

void recordReceipt(sqlite3* db, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    if (sqlite3_txn_state(db, "main") != SQLITE_TXN_WRITE) {
        throw logic_error("Приход требует транзакции записи.");
    }
    changeStock(db, variantId, quantity, "receipt");
}

// При нехватке товара выходим до фиксации: остаток и журнал сохраняют прежние значения.
bool writeOffStock(sqlite3* db, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    Transaction transaction(db);
    // Минус превращает введённые пользователем 2 штуки в изменение −2. false передаёт отказ в меню.
    if (!changeStock(db, variantId, -quantity, "write_off")) {
        return false;
    }
    transaction.commit();
    return true;
}

void recordSale(sqlite3* db, Id orderId, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    // Для продажи нужен уже созданный заказ: его номер появится в журнале и свяжет расход с чеком.
    if (orderId <= 0) {
        throw invalid_argument("Укажите номер покупки.");
    }
    // Покупка управляет общей транзакцией: отдельная фиксация продажи здесь нарушила бы откат корзины.
    if (sqlite3_txn_state(db, "main") != SQLITE_TXN_WRITE) {
        throw logic_error("Расход по покупке требует транзакции записи.");
    }
    if (!changeStock(db, variantId, -quantity, "sale", orderId)) {
        throw runtime_error("Недостаточно товара для варианта №" + to_string(variantId) +
                            ". В наличии: " + to_string(getStock(db, variantId)) + ".");
    }
}

// Отсутствующий вариант — ошибка; существующий вариант может иметь нулевой остаток.
Quantity getStock(sqlite3* db, Id variantId) {
    Statement query(db, "SELECT stock FROM variants WHERE id = ?");
    query.bind(1, variantId);
    if (!query.next()) {
        throw runtime_error("Вариант товара не найден.");
    }
    return query.integer(0);
}

// Ноль включает все варианты. Порядок записей журнала определяется их ID.
vector<StockMovement> getStockMovements(sqlite3* db, Id variantId) {
    Statement query(db, R"sql(
        SELECT variant_id, order_id, created_at, kind, delta, stock_before, stock_after
        FROM stock_movements WHERE ?1 = 0 OR variant_id = ?1 ORDER BY id
    )sql");
    query.bind(1, variantId);
    vector<StockMovement> movements;
    while (query.next()) {
        // Копируем выбранную строку до следующего next(). Для ручной операции пустой order_id читается как 0.
        movements.push_back({query.integer(0), query.integer(1), query.text(2), query.text(3),
                             query.integer(4), query.integer(5), query.integer(6)});
    }
    return movements;
}
