#pragma once

#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../stock/stock.hpp"
#include <filesystem>
#include <iosfwd>
#include <limits>
#include <stdexcept>

struct Product {
    Id id;
    Id categoryId;
    std::string name;
};

struct Variant {
    Id id;
    Id productId;
    std::string color;
    std::string size;
    Money price;
    Quantity stock;
};

struct SavedOrder {
    Id id;
    Id customerId;
    std::string date;
};

struct SavedItem {
    Id orderId;
    Id variantId;
    Quantity quantity;
    Money price;
};

struct Store {
    int catalogVersion = 0;
    std::vector<Category> categories;
    std::vector<Product> products;
    std::vector<Variant> variants;
    std::vector<Customer> customers;
    std::vector<SavedOrder> orders;
    std::vector<SavedItem> items;
    std::vector<StockMovement> movements;
};

Store loadStore();
void saveChanges(Store& store, Store&& updated);
void writeTables(std::ostream& out, const Store& store);
bool saveText(const std::filesystem::path& path, const std::string& content);
std::string utcNow();

// Записи идут по номеру. Один и тот же поиск подходит для всех списков с полем id.
template <typename Record>
const Record* findById(const std::vector<Record>& records, Id id) {
    for (const Record& record : records) {
        if (record.id == id) return &record;
    }
    return nullptr;
}

template <typename Record>
Id nextId(const std::vector<Record>& records) {
    if (records.empty()) return 1;
    const Id last = records.back().id;
    if (last == std::numeric_limits<Id>::max()) {
        throw std::overflow_error("Закончились номера записей.");
    }
    return last + 1;
}

// Пока окно магазина открыто, второе окно в этой папке не сможет менять тот же файл.
class StoreLock {
public:
    StoreLock();
    ~StoreLock();
    StoreLock(const StoreLock&) = delete;
    StoreLock& operator=(const StoreLock&) = delete;
private:
#ifdef _WIN32
    void* file_;
#else
    int file_;
#endif
};
