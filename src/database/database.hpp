#pragma once

#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../orders/orders.hpp"
#include "../stock/stock.hpp"
#include <limits>
#include <stdexcept>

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
void saveChanges(Store& store, Store& updated);

// Общая запись для хранилища и файлов отчётов.
bool saveText(const std::string& path, const std::string& content);
std::string storeTables(const Store& store);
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
