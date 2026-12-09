#include "database.hpp"

#include <sqlite3.h>
#include <stdexcept>

using namespace std;

namespace {
// Схема создаётся при первом запуске. Повторное открытие существующей базы сохраняет её данные.
constexpr char schema[] = R"sql(
CREATE TABLE IF NOT EXISTS categories (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL UNIQUE CHECK(length(trim(name)) > 0)
);
CREATE TABLE IF NOT EXISTS products (
    id INTEGER PRIMARY KEY,
    category_id INTEGER NOT NULL REFERENCES categories(id),
    model TEXT NOT NULL CHECK(length(trim(model)) > 0),
    UNIQUE(category_id, model)
);
CREATE TABLE IF NOT EXISTS variants (
    id INTEGER PRIMARY KEY,
    product_id INTEGER NOT NULL REFERENCES products(id),
    color TEXT NOT NULL CHECK(length(trim(color)) > 0),
    size TEXT NOT NULL CHECK(length(trim(size)) > 0),
    price INTEGER NOT NULL CHECK(price > 0),
    stock INTEGER NOT NULL DEFAULT 0 CHECK(stock >= 0),
    UNIQUE(product_id, color, size)
);
CREATE TABLE IF NOT EXISTS customers (
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL CHECK(length(trim(name)) > 0),
    email TEXT NOT NULL COLLATE NOCASE UNIQUE CHECK(length(trim(email)) > 0)
);
CREATE TABLE IF NOT EXISTS orders (
    id INTEGER PRIMARY KEY,
    customer_id INTEGER NOT NULL REFERENCES customers(id),
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ', 'now'))
);
CREATE TABLE IF NOT EXISTS order_items (
    order_id INTEGER NOT NULL REFERENCES orders(id),
    variant_id INTEGER NOT NULL REFERENCES variants(id),
    quantity INTEGER NOT NULL CHECK(quantity > 0),
    unit_price INTEGER NOT NULL CHECK(unit_price > 0),
    PRIMARY KEY(order_id, variant_id)
);
CREATE TABLE IF NOT EXISTS stock_movements (
    id INTEGER PRIMARY KEY,
    variant_id INTEGER NOT NULL REFERENCES variants(id),
    order_id INTEGER,
    kind TEXT NOT NULL CHECK(kind IN ('receipt', 'write_off', 'sale')),
    delta INTEGER NOT NULL,
    stock_before INTEGER NOT NULL CHECK(stock_before >= 0),
    stock_after INTEGER NOT NULL CHECK(stock_after >= 0),
    created_at TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%SZ', 'now')),
    CHECK(stock_before + delta = stock_after),
    CHECK((kind = 'receipt' AND delta > 0 AND order_id IS NULL) OR
          (kind = 'write_off' AND delta < 0 AND order_id IS NULL) OR
          (kind = 'sale' AND delta < 0 AND order_id IS NOT NULL)),
    FOREIGN KEY(order_id, variant_id) REFERENCES order_items(order_id, variant_id),
    UNIQUE(order_id, variant_id)
);
CREATE INDEX IF NOT EXISTS orders_by_customer ON orders(customer_id, id);
CREATE INDEX IF NOT EXISTS movements_by_variant ON stock_movements(variant_id, id);
)sql";

// Низкоуровневые вызовы SQLite возвращают числовые коды. Здесь ошибка становится исключением с текстом для меню.
void check(sqlite3* db, int result) {
    if (result != SQLITE_OK) {
        throw runtime_error(string("SQLite: ") + sqlite3_errmsg(db));
    }
}
} // namespace

sqlite3* openDatabase(const string& path) {
    sqlite3* db = nullptr;
    // SQLite запишет адрес соединения в db через параметр &db; result отдельно сообщает исход открытия.
    const int result = sqlite3_open(path.c_str(), &db);
    try {
        if (!db) {
            throw runtime_error("Не удалось открыть базу данных.");
        }
        check(db, result);
        // Даём другому процессу завершить запись и включаем внешние ключи для этого подключения.
        check(db, sqlite3_busy_timeout(db, 5000));
        executeSql(db, "PRAGMA foreign_keys = ON");
        // Создание таблиц и индексов завершается целиком или откатывается при ошибке.
        Transaction transaction(db);
        executeSql(db, schema);
        transaction.commit();
        return db;
    // Соединение могло открыться до сбоя настройки или создания таблиц. Освобождаем его и передаём ошибку выше.
    } catch (...) {
        closeDatabase(db);
        throw;
    }
}

void closeDatabase(sqlite3* db) {
    sqlite3_close_v2(db);
}

void executeSql(sqlite3* db, const char* sql) {
    check(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}

// Подготовленный запрос владеет ресурсом SQLite до вызова деструктора Statement.
Statement::Statement(sqlite3* db, const char* sql) {
    check(db, sqlite3_prepare_v2(db, sql, -1, &statement_, nullptr));
}

Statement::~Statement() {
    // Деструктор вызывается и при обычном выходе, и при исключении. SQLite может освободить память запроса.
    sqlite3_finalize(statement_);
}

void Statement::bind(int index, int64_t value) {
    // index обозначает место параметра в SQL (первое — 1), value содержит само число.
    check(sqlite3_db_handle(statement_), sqlite3_bind_int64(statement_, index, value));
}

// SQLITE_TRANSIENT просит SQLite скопировать строку: вызывающий код может освободить её раньше запроса.
void Statement::bind(int index, const string& value) {
    check(sqlite3_db_handle(statement_),
          sqlite3_bind_text64(statement_, index, value.data(), value.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
}

// ROW означает очередную строку, DONE — конец результата; остальные коды сообщают об ошибке.
bool Statement::next() {
    const int result = sqlite3_step(statement_);
    if (result == SQLITE_ROW) {
        return true;
    }
    if (result != SQLITE_DONE) {
        check(sqlite3_db_handle(statement_), result);
    }
    return false;
}

void Statement::execute() {
    // execute предназначен для команд записи без результата. Появление строки означает неверный способ вызова.
    if (next()) {
        throw logic_error("SQL-команда вернула строки вместо выполнения записи.");
    }
}

// Метаданные результата нужны выгрузке, чтобы записать имена полей и правильно оформить текст.
int Statement::columnCount() const {
    return sqlite3_column_count(statement_);
}

const char* Statement::columnName(int column) const {
    return sqlite3_column_name(statement_, column);
}

bool Statement::isText(int column) const {
    return sqlite3_column_type(statement_, column) == SQLITE_TEXT;
}

int64_t Statement::integer(int column) const {
    return sqlite3_column_int64(statement_, column);
}

string Statement::text(int column) const {
    // SQLite владеет этим указателем. Создаём свою строку, пока результат запроса ещё доступен.
    const auto* value = sqlite3_column_text(statement_, column);
    return value ? string(reinterpret_cast<const char*>(value),
                               sqlite3_column_bytes(statement_, column)) : string{};
}

// Для записи заранее занимаем блокировку, для чтения достаточно обычного BEGIN.
Transaction::Transaction(sqlite3* db, bool write) : db_(db) {
    executeSql(db_, write ? "BEGIN IMMEDIATE" : "BEGIN");
}

// При исключении или раннем выходе commit не вызван: отменяем промежуточные записи.
Transaction::~Transaction() {
    if (active_) {
        sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
    }
}

void Transaction::commit() {
    executeSql(db_, "COMMIT");
    // До этой строки доходим после успешного COMMIT. При выходе деструктор увидит, что откат уже не требуется.
    active_ = false;
}
