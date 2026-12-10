#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

void ensureStarterCatalog(sqlite3* db);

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

Id addCategory(sqlite3* db, const std::string& name);
Id addProduct(sqlite3* db, Id categoryId, const std::string& model);
Id addVariant(sqlite3* db, Id productId, const std::string& color,
              const std::string& size, Money price);
std::vector<Category> getCategories(sqlite3* db);
std::vector<CatalogEntry> getProductsByCategory(sqlite3* db, Id categoryId = 0);
