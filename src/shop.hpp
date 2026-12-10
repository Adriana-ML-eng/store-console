#pragma once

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

struct OrderSummary {
    Id id;
    std::string date;
    Money total;
    std::string customer;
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
// После записи файла обновлённые данные переходят в store.
void saveChanges(Store& store, Store& updated);
void ensureStarterCatalog(Store& store);

Id addCategory(Store& store, const std::string& name);
Id addProduct(Store& store, Id categoryId, const std::string& name);
Id addVariant(Store& store, Id productId, const std::string& color, const std::string& size, Money price);
std::vector<CatalogEntry> getProductsByCategory(const Store& store, Id categoryId = 0);
Id addCustomer(Store& store, const std::string& name, const std::string& email);

void receiveStock(Store& store, Id variantId, Quantity quantity);
bool writeOffStock(Store& store, Id variantId, Quantity quantity);
Quantity getStock(const Store& store, Id variantId);
std::vector<StockMovement> getStockMovements(const Store& store, Id variantId);

Id createOrder(Store& store, Id customerId, const std::vector<CartItem>& cart, Money expectedTotal);
std::vector<OrderSummary> getCustomerOrders(const Store& store, Id customerId);
std::vector<OrderSummary> getRecentReceipts(const Store& store, int limit);

std::string formatMoney(Money amount);
bool saveReceipt(const Store& store, Id orderId, const std::string& path, std::string& text);
bool exportShop(const Store& store, const std::string& path);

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
