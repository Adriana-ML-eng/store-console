#include "catalog.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>
#include <stdexcept>

Id addCategory(sqlite3* db, const std::string& name) {
    Statement query(db, "INSERT INTO categories(name) VALUES (?)");
    query.bind(1, name);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

Id addProduct(sqlite3* db, Id categoryId, const std::string& model) {
    Statement query(db, "INSERT INTO products(category_id, model) VALUES (?, ?)");
    query.bind(1, categoryId);
    query.bind(2, model);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

Id addVariant(sqlite3* db, Id productId, const std::string& color,
              const std::string& size, Money price) {
    if (price <= 0) {
        throw std::invalid_argument("Цена должна быть больше нуля.");
    }
    Statement query(db, "INSERT INTO variants(product_id, color, size, price) VALUES (?, ?, ?, ?)");
    query.bind(1, productId);
    query.bind(2, color);
    query.bind(3, size);
    query.bind(4, price);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

std::vector<Category> getCategories(sqlite3* db) {
    Statement query(db, "SELECT id, name FROM categories ORDER BY id");
    std::vector<Category> categories;
    while (query.next()) {
        categories.push_back({query.integer(0), query.text(1)});
    }
    return categories;
}

std::vector<CatalogEntry> getProductsByCategory(sqlite3* db, Id categoryId) {
    Statement query(db, R"sql(
        SELECT p.id, c.name, p.model, v.id, v.color, v.size, v.price, v.stock
        FROM products p
        JOIN categories c ON c.id = p.category_id
        LEFT JOIN variants v ON v.product_id = p.id
        WHERE ?1 = 0 OR c.id = ?1
        ORDER BY p.id, v.id
    )sql");
    query.bind(1, categoryId);
    std::vector<CatalogEntry> products;
    while (query.next()) {
        products.push_back({query.integer(0), query.text(1), query.text(2), query.integer(3),
                            query.text(4), query.text(5), query.integer(6), query.integer(7)});
    }
    return products;
}
