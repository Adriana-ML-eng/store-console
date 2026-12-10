#pragma once

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using Id = long long;
using Money = long long; // Копейки.
using Quantity = long long;

struct CartItem {
    // Ключ варианта: сочетание модели, цвета и размера.
    Id variantId;
    // Сколько единиц выбранного варианта покупатель добавил этой строкой.
    Quantity quantity;
};

struct Category {
    Id id;
    std::string name;
};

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

struct Customer {
    // Идентификатор записи в customers. В orders это значение попадёт в customer_id.
    Id id;
    std::string name;
    std::string email;
};

struct StockMovement {
    Id id;
    Id variantId;
    // Здесь 0 для прихода и ручного списания.
    Id orderId;
    std::string date;
    // Вид движения: receipt, write_off или sale.
    std::string kind;
    // Положительное число для поступления, отрицательное для расхода.
    Quantity delta;
    Quantity before;
    Quantity after;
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

struct OrderSummary {
    Id id;
    std::string date;
    Money total;
    std::string customer;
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

// Каталог
void ensureStarterCatalog(Store& store);
Id addCategory(Store& store, const std::string& name);
Id addProduct(Store& store, Id categoryId, const std::string& name);
Id addVariant(Store& store, Id productId, const std::string& color, const std::string& size, Money price);
std::vector<CatalogEntry> getProductsByCategory(const Store& store, Id categoryId = 0);

// Покупатели
Id addCustomer(Store& store, const std::string& name, const std::string& email);
const Customer& requireCustomer(const Store& store, Id customerId);

// Склад
void receiveStock(Store& store, Id variantId, Quantity quantity);
bool writeOffStock(Store& store, Id variantId, Quantity quantity);
Quantity getStock(const Store& store, Id variantId);
std::vector<StockMovement> getStockMovements(const Store& store, Id variantId);

// Эти операции меняют копию состояния, которую сохранит вызывающая функция.
void recordReceipt(Store& store, Id variantId, Quantity quantity);
void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity);

// Заказы
Id createOrder(Store& store, Id customerId, const std::vector<CartItem>& cart, Money expectedTotal);
std::vector<OrderSummary> getCustomerOrders(const Store& store, Id customerId);
std::vector<OrderSummary> getRecentReceipts(const Store& store, int limit);

// Общий расчёт суммы используется при покупке и печати чека.
Money checkedLineTotal(Quantity quantity, Money price);
void addToTotal(Money& total, Money amount);

// Текстовое хранилище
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

// Чеки и выгрузка
std::string formatMoney(Money amount);
bool saveReceipt(const Store& store, Id orderId, const std::string& path, std::string& text);
bool exportShop(const Store& store, const std::string& path);

// Экран и ввод кассы
struct EndOfInput {};

struct Sale {
    Id customerId = 0;
    std::vector<CartItem> cart;
    Money total = 0;
};

void configureTerminal();
bool hasInteractiveMenu();
std::string readLine();
std::string highlighted(const std::string& text);
void showTextMenu(bool expanded = false);
int chooseAction(bool emptyCatalog);
int chooseSaleCustomer(const std::vector<Customer>& customers);
Sale prepareRegisterSale(const std::vector<Customer>& customers, const std::vector<CatalogEntry>& catalog, int buyer);
Id chooseReceipt(const std::vector<OrderSummary>& receipts);
