#include "catalog.hpp"
#include "../database/database.hpp"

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

vector<Category> getCategories(const Store& store) {
    return store.categories;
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
