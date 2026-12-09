#include "catalog.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>
#include <stdexcept>

using namespace std;

// SQLite присваивает номер категории; консоль показывает его для добавления моделей.
Id addCategory(sqlite3* db, const string& name) {
    Statement query(db, "INSERT INTO categories(name) VALUES (?)");
    // Первый знак вопроса — место для названия. bind передаёт текст в SQLite отдельно от SQL-команды.
    query.bind(1, name);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

// Внешний ключ category_id связывает модель с существующей категорией.
Id addProduct(sqlite3* db, Id categoryId, const string& model) {
    Statement query(db, "INSERT INTO products(category_id, model) VALUES (?, ?)");
    // Для новой модели первый параметр — ID категории, второй — введённое название.
    query.bind(1, categoryId);
    query.bind(2, model);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

Id addVariant(sqlite3* db, Id productId, const string& color,
              const string& size, Money price) {
    // Консоль уже перевела цену в копейки: сюда для 350,50 ₽ приходит 35050.
    if (price <= 0) {
        throw invalid_argument("Цена должна быть больше нуля.");
    }
    // Цена относится к варианту. Начальный остаток 0 устанавливается схемой таблицы.
    Statement query(db, "INSERT INTO variants(product_id, color, size, price) VALUES (?, ?, ?, ?)");
    query.bind(1, productId);
    query.bind(2, color);
    // Размер хранится строкой: допустимы и «42», и «M».
    query.bind(3, size);
    query.bind(4, price);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

// Список категорий используется для выбора фильтра в меню каталога.
vector<Category> getCategories(sqlite3* db) {
    Statement query(db, "SELECT id, name FROM categories ORDER BY id");
    // Каждый вызов next() выбирает следующую строку. В SELECT столбец 0 — id, столбец 1 — name.
    vector<Category> categories;
    while (query.next()) {
        categories.push_back({query.integer(0), query.text(1)});
    }
    return categories;
}

// При фильтре 0 выбираем все категории. LEFT JOIN сохраняет в выдаче модели без вариантов.
vector<CatalogEntry> getProductsByCategory(sqlite3* db, Id categoryId) {
    Statement query(db, R"sql(
        SELECT p.id, c.name, p.model, v.id, v.color, v.size, v.price, v.stock
        FROM products p
        JOIN categories c ON c.id = p.category_id
        LEFT JOIN variants v ON v.product_id = p.id
        WHERE ?1 = 0 OR c.id = ?1
        ORDER BY p.id, v.id
    )sql");
    query.bind(1, categoryId);
    // Для каждой комбинации цвета и размера запрос возвращает отдельную строку одной модели.
    vector<CatalogEntry> products;
    while (query.next()) {
        // Порядок полей CatalogEntry здесь повторяет SELECT. У модели без вариантов v.id равен NULL и читается как 0.
        products.push_back({query.integer(0), query.text(1), query.text(2), query.integer(3),
                            query.text(4), query.text(5), query.integer(6), query.integer(7)});
    }
    return products;
}
