#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct Store;

void ensureStarterCatalog(Store& store);

struct Category {
    Id id;
    std::string name;
};

// Одна строка каталога соответствует варианту. У модели без вариантов variantId равен 0.
struct CatalogEntry {
    // Общий номер модели для всех её цветов и размеров.
    Id productId;
    std::string category;
    std::string model;
    // По этому номеру корзина и склад выбирают конкретное исполнение модели.
    Id variantId;
    std::string color;
    std::string size;
    // Стоимость одной единицы в копейках.
    Money price;
    // Число единиц данного варианта на складе.
    Quantity stock;
};

Id addCategory(Store& store, const std::string& name);
Id addProduct(Store& store, Id categoryId, const std::string& model);
Id addVariant(Store& store, Id productId, const std::string& color,
              const std::string& size, Money price);
std::vector<Category> getCategories(const Store& store);
std::vector<CatalogEntry> getProductsByCategory(const Store& store, Id categoryId = 0);
