#include "catalog.hpp"
#include "../database/database.hpp"
#include "../stock/stock.hpp"

using namespace std;

Id addCategory(Store& store, const string& name) {
    for (const Category& category : store.categories) {
        if (category.name == name) throw runtime_error("Категория с таким названием уже есть.");
    }
    const Id id = nextId(store.categories);
    store.categories.push_back({id, name});
    return id;
}

Id addProduct(Store& store, Id categoryId, const string& model) {
    if (!findById(store.categories, categoryId)) throw runtime_error("Категория не найдена.");
    for (const Product& product : store.products) {
        if (product.categoryId == categoryId && product.name == model) {
            throw runtime_error("В этой категории уже есть такая модель.");
        }
    }
    const Id id = nextId(store.products);
    store.products.push_back({id, categoryId, model});
    return id;
}

Id addVariant(Store& store, Id productId, const string& color, const string& size, Money price) {
    if (price <= 0) throw invalid_argument("Цена должна быть больше нуля.");
    if (!findById(store.products, productId)) throw runtime_error("Модель не найдена.");
    for (const Variant& variant : store.variants) {
        if (variant.productId == productId && variant.color == color && variant.size == size) {
            throw runtime_error("У этой модели уже есть такой цвет и размер.");
        }
    }
    const Id id = nextId(store.variants);
    store.variants.push_back({id, productId, color, size, price, 0});
    return id;
}

vector<CatalogEntry> getProductsByCategory(const Store& store, Id categoryId) {
    vector<CatalogEntry> catalog;
    for (const Product& product : store.products) {
        if (categoryId != 0 && product.categoryId != categoryId) continue;
        const Category* category = findById(store.categories, product.categoryId);
        bool hasVariant = false;
        for (const Variant& variant : store.variants) {
            if (variant.productId != product.id) continue;
            catalog.push_back({product.id, category->name, product.name, variant.id,
                               variant.color, variant.size, variant.price, variant.stock});
            hasVariant = true;
        }
        // Модель показывается в каталоге сразу, даже пока у неё нет вариантов.
        if (!hasVariant) catalog.push_back({product.id, category->name, product.name, 0, {}, {}, 0, 0});
    }
    return catalog;
}

// Стартовый ассортимент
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
    for (const Category& category : store.categories) {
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
    saveChanges(store, updated);
}
