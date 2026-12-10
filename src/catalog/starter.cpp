#include "catalog.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"
#include <utility>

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

Id findOrAddCategory(Store& store, const char* name) {
    for (const Category& category : getCategories(store)) {
        if (category.name == name) {
            return category.id;
        }
    }
    return addCategory(store, name);
}

void addMissingItem(Store& store, const StarterItem& item) {
    const Id categoryId = findOrAddCategory(store, item.category);
    Id productId = 0;
    for (const CatalogEntry& entry : getProductsByCategory(store, categoryId)) {
        if (entry.model == item.model) {
            productId = entry.productId;
            // Существующий вариант сохраняет свою цену и фактический остаток.
            if (entry.variantId != 0 && entry.color == item.color && entry.size == item.size) {
                return;
            }
        }
    }
    if (productId == 0) {
        productId = addProduct(store, categoryId, item.model);
    }
    const Id variantId = addVariant(store, productId, item.color, item.size, item.rubles * 100);
    recordReceipt(store, variantId, item.stock);
}
} // namespace

void ensureStarterCatalog(Store& store) {
    if (store.catalogVersion >= 1) return;
    Store updated = store;
    for (const StarterItem& item : collection) {
        addMissingItem(updated, item);
    }
    updated.catalogVersion = 1;
    saveChanges(store, std::move(updated));
}
