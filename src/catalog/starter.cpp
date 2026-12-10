#include "catalog.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"

#include <map>
#include <set>
#include <tuple>

namespace {
struct StarterItem {
    const char* category;
    const char* model;
    const char* color;
    const char* size;
    Money rubles;
    Quantity stock;
};

// Ассортимент и цены придуманы для учебного магазина.
constexpr StarterItem collection[] = {
    {"Сумки", "Сумка Jackie", "Бордовый", "Средняя", 165000, 3},
    {"Сумки", "Сумка Jackie", "Чёрный", "Мини", 125000, 4},
    {"Сумки", "Сумка GG Marmont", "Пудровый", "Малая", 148000, 4},
    {"Обувь", "Лоферы Horsebit", "Чёрный", "41", 76000, 5},
    {"Обувь", "Лоферы Horsebit", "Чёрный", "42", 76000, 6},
    {"Обувь", "Кеды Ace", "Белый", "38", 59500, 7},
    {"Обувь", "Кеды Ace", "Белый", "42", 59500, 5},
    {"Аксессуары", "Ремень Double G", "Коньячный", "90 см", 38500, 8},
    {"Аксессуары", "Платок Flora", "Изумрудный", "70 × 70 см", 24000, 6},
    {"Аксессуары", "Картхолдер GG", "Бежевый", "Компактный", 21500, 9},
    {"Одежда", "Поло Web", "Молочный", "M", 42000, 5},
    {"Одежда", "Поло Web", "Тёмно-синий", "L", 42000, 4},
};
} // namespace

void ensureStarterCatalog(sqlite3* db) {
    Transaction transaction(db);
    Statement version(db, "PRAGMA user_version");
    version.next();
    if (version.integer(0) >= 1) return;

    std::map<std::string, Id> categories;
    std::map<std::pair<Id, std::string>, Id> models;
    std::set<std::tuple<Id, std::string, std::string>> variants;
    for (const auto& category : getCategories(db)) categories.emplace(category.name, category.id);
    for (const auto& entry : getProductsByCategory(db)) {
        models.emplace(std::make_pair(categories.at(entry.category), entry.model), entry.productId);
        if (entry.variantId) variants.emplace(entry.productId, entry.color, entry.size);
    }

    for (const auto& item : collection) {
        Id& category = categories[item.category];
        if (!category) category = addCategory(db, item.category);
        Id& model = models[{category, item.model}];
        if (!model) model = addProduct(db, category, item.model);
        if (variants.emplace(model, item.color, item.size).second) {
            const Id variant = addVariant(db, model, item.color, item.size, item.rubles * 100);
            recordReceipt(db, variant, item.stock);
        }
    }
    executeSql(db, "PRAGMA user_version = 1");
    transaction.commit();
}
