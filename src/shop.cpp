#include "shop.hpp"

#include <algorithm>
#include <filesystem>
#include <limits>
#include <stdexcept>

#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

using namespace std;

namespace {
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

constexpr char dataFile[] = "shop-data.txt";
constexpr char lockFile[] = "shop-data.lock";
constexpr char categoriesHeader[] = "[categories: id, name]";
constexpr char productsHeader[] = "[products: id, category_id, model]";
constexpr char variantsHeader[] = "[variants: id, product_id, color, size, price_kopecks, stock]";
constexpr char customersHeader[] = "[customers: id, name, email]";
constexpr char ordersHeader[] = "[orders: id, customer_id, created_at]";
constexpr char itemsHeader[] = "[order_items: order_id, variant_id, quantity, unit_price_kopecks]";
constexpr char movementsHeader[] = "[stock_movements: id, variant_id, order_id_or_0, kind, delta, before, after, created_at]";

void require(bool correct) {
    if (!correct) throw runtime_error("Не удалось прочитать shop-data.txt: проверьте формат и целостность файла.");
}

void expectLine(istream& in, const string& expected) {
    string line;
    require(static_cast<bool>(getline(in, line)) && line == expected);
}

bool hasRow(istream& in) {
    const int first = in.peek();
    require(first != char_traits<char>::eof());
    if (first != '\n') return true;
    in.get();
    return false;
}

void finishRow(istream& in) {
    require(in.get() == '\n');
}

template <typename Record>
void appendRecord(vector<Record>& records, const Record& row) {
    require(row.id > 0 && (records.empty() || records.back().id < row.id));
    records.push_back(row);
}
} // namespace

static bool saveText(const filesystem::path& path, const string& content);

Store loadStore() {
    if (!filesystem::exists(dataFile)) {
        if (filesystem::exists("shop.db")) {
            throw runtime_error("Найдена прежняя база shop.db. Выполните перенос через tools/migrate_shop.py.");
        }
        return {};
    }

    ifstream in(dataFile);
    Store store;
    string name;
    int version;
    require(static_cast<bool>(in >> name >> version >> store.catalogVersion));
    require(name == "SHOP_DATA" && version == 1 && store.catalogVersion >= 0);
    finishRow(in);

    expectLine(in, categoriesHeader);
    while (hasRow(in)) {
        Category row{};
        in >> row.id >> quoted(row.name);
        finishRow(in);
        appendRecord(store.categories, row);
    }

    expectLine(in, productsHeader);
    while (hasRow(in)) {
        Product row{};
        in >> row.id >> row.categoryId >> quoted(row.name);
        finishRow(in);
        require(findById(store.categories, row.categoryId) != nullptr);
        appendRecord(store.products, row);
    }

    expectLine(in, variantsHeader);
    while (hasRow(in)) {
        Variant row{};
        in >> row.id >> row.productId >> quoted(row.color) >> quoted(row.size) >> row.price >> row.stock;
        finishRow(in);
        require(row.price > 0 && row.stock >= 0 && findById(store.products, row.productId) != nullptr);
        appendRecord(store.variants, row);
    }

    expectLine(in, customersHeader);
    while (hasRow(in)) {
        Customer row{};
        in >> row.id >> quoted(row.name) >> quoted(row.email);
        finishRow(in);
        appendRecord(store.customers, row);
    }

    expectLine(in, ordersHeader);
    while (hasRow(in)) {
        SavedOrder row{};
        in >> row.id >> row.customerId >> quoted(row.date);
        finishRow(in);
        require(findById(store.customers, row.customerId) != nullptr);
        appendRecord(store.orders, row);
    }

    expectLine(in, itemsHeader);
    while (hasRow(in)) {
        SavedItem row{};
        in >> row.orderId >> row.variantId >> row.quantity >> row.price;
        finishRow(in);
        require(row.quantity > 0 && row.price > 0 && findById(store.orders, row.orderId) != nullptr &&
                findById(store.variants, row.variantId) != nullptr);
        if (!store.items.empty()) {
            const SavedItem& last = store.items.back();
            require(last.orderId < row.orderId || (last.orderId == row.orderId && last.variantId < row.variantId));
        }
        store.items.push_back(row);
    }

    expectLine(in, movementsHeader);
    while (hasRow(in)) {
        StockMovement row{};
        in >> row.id >> row.variantId >> row.orderId >> quoted(row.kind) >> row.delta
           >> row.before >> row.after >> quoted(row.date);
        finishRow(in);
        require(row.before >= 0 && row.after >= 0 && row.delta == row.after - row.before &&
                findById(store.variants, row.variantId) != nullptr);
        if (row.kind == "sale") {
            require(row.delta < 0 && findById(store.orders, row.orderId) != nullptr);
        } else {
            require(row.orderId == 0 && ((row.kind == "receipt" && row.delta > 0) ||
                                        (row.kind == "write_off" && row.delta < 0)));
        }
        appendRecord(store.movements, row);
    }
    expectLine(in, "END");
    require(in.peek() == char_traits<char>::eof() && !in.bad());
    return store;
}

static void writeTables(ostream& out, const Store& store) {
    out << categoriesHeader << '\n';
    for (const Category& row : store.categories) {
        out << row.id << '\t' << quoted(row.name) << '\n';
    }
    out << '\n' << productsHeader << '\n';
    for (const Product& row : store.products) {
        out << row.id << '\t' << row.categoryId << '\t' << quoted(row.name) << '\n';
    }
    out << '\n' << variantsHeader << '\n';
    for (const Variant& row : store.variants) {
        out << row.id << '\t' << row.productId << '\t' << quoted(row.color) << '\t' << quoted(row.size)
            << '\t' << row.price << '\t' << row.stock << '\n';
    }
    out << '\n' << customersHeader << '\n';
    for (const Customer& row : store.customers) {
        out << row.id << '\t' << quoted(row.name) << '\t' << quoted(row.email) << '\n';
    }
    out << '\n' << ordersHeader << '\n';
    for (const SavedOrder& row : store.orders) {
        out << row.id << '\t' << row.customerId << '\t' << quoted(row.date) << '\n';
    }
    out << '\n' << itemsHeader << '\n';
    for (const SavedItem& row : store.items) {
        out << row.orderId << '\t' << row.variantId << '\t' << row.quantity << '\t' << row.price << '\n';
    }
    out << '\n' << movementsHeader << '\n';
    for (const StockMovement& row : store.movements) {
        out << row.id << '\t' << row.variantId << '\t' << row.orderId << '\t' << quoted(row.kind)
            << '\t' << row.delta << '\t' << row.before << '\t' << row.after << '\t' << quoted(row.date) << '\n';
    }
    out << '\n';
}

void saveChanges(Store& store, Store& updated) {
    ostringstream text;
    text << "SHOP_DATA 1 " << updated.catalogVersion << '\n';
    writeTables(text, updated);
    text << "END\n";
    if (!saveText(dataFile, text.str())) {
        throw runtime_error("Не удалось сохранить shop-data.txt.");
    }
    // Касса получает новое состояние только после успешной записи всего файла.
    store = move(updated);
}

static string utcNow() {
    const time_t now = time(nullptr);
    const tm* utc = gmtime(&now);
    if (!utc) throw runtime_error("Не удалось получить дату операции.");
    char date[32];
    if (!strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", utc)) {
        throw runtime_error("Не удалось записать дату операции.");
    }
    return date;
}

StoreLock::StoreLock() {
#ifdef _WIN32
    file_ = CreateFileA(lockFile, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_ == INVALID_HANDLE_VALUE) {
        throw runtime_error("Не удалось открыть хранилище. Проверьте, не запущен ли магазин в другом окне.");
    }
#else
    file_ = open(lockFile, O_CREAT | O_RDWR, 0600);
    if (file_ == -1) throw runtime_error("Не удалось открыть хранилище.");
    if (flock(file_, LOCK_EX | LOCK_NB) != 0) {
        close(file_);
        throw runtime_error("Не удалось заблокировать хранилище. Проверьте, не запущен ли магазин в другом окне.");
    }
#endif
}

StoreLock::~StoreLock() {
#ifdef _WIN32
    CloseHandle(file_);
#else
    close(file_);
#endif
}

bool saveText(const filesystem::path& path, const string& content) {
    namespace fs = filesystem;
    error_code error;
    // У чека путь содержит receipts/, а у shop.txt родительская папка в пути не указана.
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), error);
        if (error) {
            return false;
        }
    }

    // create_directory резервирует имя за одной записью. После сбоя занятые имена пропускаем.
    fs::path staging;
    for (unsigned long long suffix = 0; ; ++suffix) {
        staging = path;
        staging += ".tmp." + to_string(suffix);
        if (fs::create_directory(staging, error)) {
            break;
        }
        if (error && error != errc::file_exists) {
            return false;
        }
    }
    const auto temporary = staging / "content";
    ofstream out(temporary, ios::binary);
    out << content;
    // Закрытие дописывает буфер на диск. Проверка потока ниже учитывает ошибку этой последней записи.
    out.close();
    if (out) {
        fs::rename(temporary, path, error);
    }
    // Запоминаем исход сохранения до уборки временных файлов: у уборки собственный код ошибки.
    const bool saved = out && !error;
    error_code cleanupError;
    fs::remove(temporary, cleanupError);
    fs::remove(staging, cleanupError);
    return saved;
}

// Каталог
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

// Покупатели
namespace {
string emailKey(string email) {
    // Как в прежней базе, регистр латинских букв в адресе не влияет на уникальность.
    for (char& letter : email) {
        if (letter >= 'A' && letter <= 'Z') letter = letter - 'A' + 'a';
    }
    return email;
}
}

Id addCustomer(Store& store, const string& name, const string& email) {
    const string key = emailKey(email);
    for (const Customer& customer : store.customers) {
        if (emailKey(customer.email) == key) {
            throw domain_error("Эта почта уже зарегистрирована. Введите другую или / для возврата.");
        }
    }
    const Id id = nextId(store.customers);
    store.customers.push_back({id, name, email});
    return id;
}


// Склад
namespace {
void requireQuantity(Quantity quantity) {
    if (quantity <= 0) throw invalid_argument("Количество должно быть больше нуля.");
}

bool changeStock(Store& store, Id variantId, Quantity delta, const string& kind, Id orderId = 0) {
    for (Variant& variant : store.variants) {
        if (variant.id != variantId) continue;
        const Quantity before = variant.stock;
        if (delta < -before) return false;
        if (delta > numeric_limits<Quantity>::max() - before) throw overflow_error("Остаток слишком велик.");

        const Quantity after = before + delta;
        store.movements.push_back({nextId(store.movements), variantId, orderId, utcNow(),
                                   kind, delta, before, after});
        variant.stock = after;
        return true;
    }
    throw runtime_error("Вариант товара не найден.");
}
}

static void recordReceipt(Store& store, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    changeStock(store, variantId, quantity, "receipt");
}

void receiveStock(Store& store, Id variantId, Quantity quantity) {
    Store updated = store;
    recordReceipt(updated, variantId, quantity);
    saveChanges(store, updated);
}

bool writeOffStock(Store& store, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    Store updated = store;
    if (!changeStock(updated, variantId, -quantity, "write_off")) return false;
    saveChanges(store, updated);
    return true;
}

static void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    if (orderId <= 0) throw invalid_argument("Укажите номер покупки.");
    if (!changeStock(store, variantId, -quantity, "sale", orderId)) {
        throw runtime_error("Недостаточно товара для варианта №" + to_string(variantId) +
                            ". В наличии: " + to_string(getStock(store, variantId)) + ".");
    }
}

Quantity getStock(const Store& store, Id variantId) {
    const Variant* variant = findById(store.variants, variantId);
    if (!variant) throw runtime_error("Вариант товара не найден.");
    return variant->stock;
}

vector<StockMovement> getStockMovements(const Store& store, Id variantId) {
    vector<StockMovement> movements;
    for (const StockMovement& movement : store.movements) {
        if (variantId == 0 || movement.variantId == variantId) movements.push_back(movement);
    }
    return movements;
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

// Заказы
namespace {
bool byVariantId(const CartItem& first, const CartItem& second) {
    return first.variantId < second.variantId;
}

vector<CartItem> combineCart(const vector<CartItem>& cart) {
    if (cart.empty()) {
        throw invalid_argument("Корзина пуста.");
    }
    vector<CartItem> positions;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw invalid_argument("Укажите номер варианта и положительное количество.");
        }
        // Ищем вариант среди уже добавленных позиций.
        size_t index = 0;
        while (index < positions.size() && positions[index].variantId != item.variantId) {
            ++index;
        }
        if (index == positions.size()) {
            positions.push_back(item);
        } else {
            Quantity& quantity = positions[index].quantity;
            if (item.quantity > numeric_limits<Quantity>::max() - quantity) {
                throw overflow_error("Количество товара слишком велико.");
            }
            quantity += item.quantity;
        }
    }
    // Сохраняем привычный порядок списаний в складском журнале.
    sort(positions.begin(), positions.end(), byVariantId);
    return positions;
}

const Customer& requireCustomer(const Store& store, Id customerId) {
    const Customer* customer = findById(store.customers, customerId);
    if (!customer) throw runtime_error("Покупатель не найден.");
    return *customer;
}

Money checkedLineTotal(Quantity quantity, Money price) {
    if (quantity <= 0 || price <= 0) {
        throw invalid_argument("Цена и количество позиции должны быть больше нуля.");
    }
    if (quantity > numeric_limits<Money>::max() / price) {
        throw overflow_error("Стоимость позиции слишком велика.");
    }
    return quantity * price;
}

void addToTotal(Money& total, Money amount) {
    if (amount > numeric_limits<Money>::max() - total) {
        throw overflow_error("Сумма покупки слишком велика.");
    }
    total += amount;
}
} // namespace

Id createOrder(Store& store, Id customerId, const vector<CartItem>& cart, Money expectedTotal) {
    const vector<CartItem> positions = combineCart(cart);
    requireCustomer(store, customerId);

    // Если проверка или запись файла завершится ошибкой, исходные данные останутся в store.
    Store updated = store;
    const Id orderId = nextId(updated.orders);
    updated.orders.push_back({orderId, customerId, utcNow()});
    Money total = 0;
    for (const CartItem& item : positions) {
        const Variant* variant = findById(updated.variants, item.variantId);
        if (!variant) throw runtime_error("Вариант товара не найден.");
        updated.items.push_back({orderId, item.variantId, item.quantity, variant->price});
        recordSale(updated, orderId, item.variantId, item.quantity);
        addToTotal(total, checkedLineTotal(item.quantity, variant->price));
    }
    if (total != expectedTotal) {
        throw runtime_error("Цена изменилась. Откройте продажу заново для проверки суммы.");
    }
    saveChanges(store, updated);
    return orderId;
}

static Money getOrderTotal(const Store& store, Id orderId) {
    Money total = 0;
    for (const SavedItem& item : store.items) {
        if (item.orderId == orderId) addToTotal(total, checkedLineTotal(item.quantity, item.price));
    }
    if (total == 0) throw runtime_error("Покупка не найдена.");
    return total;
}

vector<OrderSummary> getCustomerOrders(const Store& store, Id customerId) {
    requireCustomer(store, customerId);
    vector<OrderSummary> orders;
    for (const SavedOrder& order : store.orders) {
        if (order.customerId == customerId) {
            orders.push_back({order.id, order.date, getOrderTotal(store, order.id), {}});
        }
    }
    return orders;
}

vector<OrderSummary> getRecentReceipts(const Store& store, int limit) {
    vector<OrderSummary> receipts;
    for (size_t i = store.orders.size(); i > 0; --i) {
        if (limit >= 0 && receipts.size() == static_cast<size_t>(limit)) break;
        const SavedOrder& order = store.orders[i - 1];
        receipts.push_back({order.id, order.date, getOrderTotal(store, order.id),
                            requireCustomer(store, order.customerId).name});
    }
    return receipts;
}

// Чеки и выгрузка
// Остаток от деления — копейки; сохраняем две цифры, даже если их меньше десяти.
string formatMoney(Money amount) {
    ostringstream result;
    result << amount / 100 << ',' << setfill('0') << setw(2) << amount % 100 << " ₽";
    return result.str();
}

static void writeReceipt(ostream& out, const Store& store, Id orderId) {
    const SavedOrder* order = findById(store.orders, orderId);
    if (!order) throw runtime_error("Покупка не найдена.");

    out << "Чек покупки №" << orderId << '\n'
        << "Дата (UTC): " << order->date << "\nПокупатель: "
        << requireCustomer(store, order->customerId).name << "\n\n";
    Money total = 0;
    for (const SavedItem& item : store.items) {
        if (item.orderId != orderId) continue;
        const Variant* variant = findById(store.variants, item.variantId);
        const Product* product = findById(store.products, variant->productId);
        // Берём остатки из движения именно этой покупки.
        const StockMovement* sale = nullptr;
        for (const StockMovement& movement : store.movements) {
            if (movement.orderId == orderId && movement.variantId == item.variantId) {
                sale = &movement;
                break;
            }
        }
        if (!sale || sale->delta != -item.quantity) {
            throw runtime_error("В журнале отсутствует корректное списание по покупке.");
        }
        const Money amount = checkedLineTotal(item.quantity, item.price);
        addToTotal(total, amount);
        out << product->name << " · " << variant->color << " · " << variant->size
            << " (вариант №" << variant->id << ")\n"
            << item.quantity << " шт. × " << formatMoney(item.price) << " = " << formatMoney(amount) << '\n'
            << "Остаток до → после: " << sale->before << " → " << sale->after << " шт.\n\n";
    }
    if (total == 0) throw runtime_error("Покупка не найдена.");
    out << "Итого: " << formatMoney(total) << '\n';
}

bool saveReceipt(const Store& store, Id orderId, const string& path, string& text) {
    ostringstream receipt;
    writeReceipt(receipt, store, orderId);
    text = receipt.str();
    return saveText(path, text);
}

bool exportShop(const Store& store, const string& path) {
    ostringstream exportText;
    exportText << "STORE 1\n\n";
    writeTables(exportText, store);
    return saveText(path, exportText.str());
}
