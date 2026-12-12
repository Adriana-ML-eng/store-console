// Магазин Gucci — учебный проект пяти участников.
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace std;

// -----------------------------------------------------------------------------
// Структуры данных и поиск по номеру
// -----------------------------------------------------------------------------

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
    string name;
};

struct Product {
    Id id;
    Id categoryId;
    string name;
};

struct Variant {
    Id id;
    Id productId;
    string color;
    string size;
    Money price;
    Quantity stock;
};

struct CatalogEntry {
    // Общий номер модели для всех её цветов и размеров.
    Id productId;
    string category;
    string model;
    // По этому номеру корзина и склад выбирают конкретное исполнение модели.
    Id variantId;
    string color;
    string size;
    // Стоимость одной единицы в копейках.
    Money price;
    // Число единиц данного варианта на складе.
    Quantity stock;
};

struct Customer {
    // Идентификатор записи в customers. В orders это значение попадёт в customer_id.
    Id id;
    string name;
    string email;
};

struct StockMovement {
    Id id;
    Id variantId;
    // Здесь 0 для прихода и ручного списания.
    Id orderId;
    string date;
    // Вид движения: receipt, write_off или sale.
    string kind;
    // Положительное число для поступления, отрицательное для расхода.
    Quantity delta;
    Quantity before;
    Quantity after;
};

struct SavedOrder {
    Id id;
    Id customerId;
    string date;
};

struct SavedItem {
    Id orderId;
    Id variantId;
    Quantity quantity;
    Money price;
};

struct OrderSummary {
    Id id;
    string date;
    Money total;
    string customer;
};

struct Store {
    int catalogVersion = 0;
    vector<Category> categories;
    vector<Product> products;
    vector<Variant> variants;
    vector<Customer> customers;
    vector<SavedOrder> orders;
    vector<SavedItem> items;
    vector<StockMovement> movements;
};

// Записи идут по номеру. Один и тот же поиск подходит для всех списков с полем id.
template <typename Record>
const Record* findById(const vector<Record>& records, Id id) {
    for (const Record& record : records) {
        if (record.id == id) return &record;
    }
    return nullptr;
}

template <typename Record>
Id nextId(const vector<Record>& records) {
    if (records.empty()) return 1;
    const Id last = records.back().id;
    if (last == numeric_limits<Id>::max()) throw overflow_error("Закончились номера записей.");
    return last + 1;
}

// Эти функции вызываются раньше, чем определяются их разделы.
void recordReceipt(Store& store, Id variantId, Quantity quantity);
void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity);
string formatMoney(Money amount);
void showAndSaveReceipt(const Store& store, Id orderId);

// -----------------------------------------------------------------------------
// Общие функции ввода
// -----------------------------------------------------------------------------

struct EndOfInput {};
struct BackToMenu {};

string readLine() {
#ifdef _WIN32
    // Читаем клавиатуру как UTF-16. При перенаправленном stdin остаётся обычный UTF-8.
    const HANDLE keyboard = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode;
    if (GetConsoleMode(keyboard, &mode)) {
        wstring line;
        wchar_t chunk[256];
        do {
            DWORD count = 0;
            if (!ReadConsoleW(keyboard, chunk, 256, &count, nullptr) || count == 0) {
                throw EndOfInput{};
            }
            line.append(chunk, count);
        } while (line.back() != L'\n');
        if (line.front() == L'\x1a') throw EndOfInput{};
        line.pop_back();
        if (line.empty()) return {};
        const int length = static_cast<int>(line.size());
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.data(), length, nullptr, 0, nullptr, nullptr);
        string text(bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.data(), length, text.data(), bytes, nullptr, nullptr);
        return text;
    }
#endif
    string input;
    if (!getline(cin, input)) throw EndOfInput{};
    return input;
}

// Ввод чисел и цен
Id parseNumber(const string& input) {
    if (!input.empty() && input.find_first_not_of("0123456789") == string::npos) {
        try {
            return stoll(input);
        } catch (const out_of_range&) {
            // Слишком длинное число обрабатываем так же, как неверный ввод.
        }
    }
    throw invalid_argument("Введите целое неотрицательное число.");
}

Money parsePrice(const string& input) {
    const size_t separator = input.find_first_of(",.");
    const Money rubles = parseNumber(input.substr(0, separator));
    // Разбираем дробную часть как целое число: 350,5 и 350,50 дают одинаковую цену.
    Money kopecks = 0;
    if (separator != string::npos) {
        const string fraction = input.substr(separator + 1);
        if (fraction.empty() || fraction.size() > 2) {
            throw invalid_argument("Укажите одну или две цифры после разделителя.");
        }
        kopecks = parseNumber(fraction) * (fraction.size() == 1 ? 10 : 1);
    }
    // Цена хранится в копейках. Проверка гарантирует, что умножение рублей на 100 поместится в Money.
    if (rubles > (numeric_limits<Money>::max() - kopecks) / 100) {
        throw overflow_error("Цена слишком велика.");
    }
    return rubles * 100 + kopecks;
}

string readText(const char* prompt) {
    cout << prompt << flush;
    string input = readLine();
    // Убираем пробелы только по краям: имя покупателя или модели может состоять из нескольких слов.
    const auto first = input.find_first_not_of(" \t\r");
    // npos означает, что поиск дошёл до конца строки. Такой ответ состоял только из пробелов.
    if (first == string::npos) throw invalid_argument("Введите значение.");
    input = input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
    if (input == "/") {
        throw BackToMenu{};
    }
    return input;
}

Id readNumber(const char* prompt) {
    for (;;) {
        try {
            return parseNumber(readText(prompt));
        } catch (const invalid_argument&) {
            cout << "Введите целое число или / для возврата в меню.\n";
        }
    }
}

Money readPrice() {
    return parsePrice(readText("Цена в рублях (например, 350,50): "));
}

// -----------------------------------------------------------------------------
// Текстовое хранилище shop-data.txt — общая часть
// -----------------------------------------------------------------------------

bool saveText(const string& filename, const string& content) {
    const filesystem::path path = filename;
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

namespace {
constexpr char dataFile[] = "shop-data.txt";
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

Store loadStore() {
    if (!filesystem::exists(dataFile)) {
        if (filesystem::exists("shop.db")) {
            throw runtime_error("Найдена прежняя база shop.db. Для переноса покупок в shop-data.txt см. раздел «Прежняя база» в README.");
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

string storeTables(const Store& store) {
    ostringstream out;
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
    return out.str();
}

void saveChanges(Store& store, Store& updated) {
    const string text = "SHOP_DATA 1 " + to_string(updated.catalogVersion) + "\n" + storeTables(updated) + "END\n";
    if (!saveText(dataFile, text)) {
        throw runtime_error("Не удалось сохранить shop-data.txt.");
    }
    // Касса получает новое состояние только после успешной записи всего файла.
    store = move(updated);
}

string utcNow() {
    const time_t now = time(nullptr);
    const tm* utc = gmtime(&now);
    if (!utc) throw runtime_error("Не удалось получить дату операции.");
    char date[32];
    if (!strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", utc)) {
        throw runtime_error("Не удалось записать дату операции.");
    }
    return date;
}

// -----------------------------------------------------------------------------
// 1. Алена — каталог
// -----------------------------------------------------------------------------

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

vector<CatalogEntry> getProductsByCategory(const Store& store, Id categoryId = 0) {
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

void showCategories(const Store& store) {
    cout << "Категории:\n";
    for (const Category& category : store.categories) {
        cout << "№" << category.id << " · " << category.name << '\n';
    }
}

void showCatalog(const Store& store) {
    showCategories(store);
    // Номер здесь выбирает фильтр списка. Для покупки дальше понадобится номер варианта из этого списка.
    const Id categoryId = readNumber("Номер категории (0 — все): ");
    const auto catalog = getProductsByCategory(store, categoryId);
    if (catalog.empty()) {
        cout << "Товаров в этой выборке нет.\n";
    }
    for (const CatalogEntry& entry : catalog) {
        cout << "Модель №" << entry.productId << " · " << entry.category << " · " << entry.model;
        // Модель уже может существовать в каталоге, даже если ей ещё не добавили варианты.
        if (entry.variantId == 0) {
            cout << " · без вариантов\n";
        } else {
            cout << " · вариант №" << entry.variantId << " · " << entry.color << " · " << entry.size
                      << " · " << formatMoney(entry.price) << " · остаток " << entry.stock << " шт.\n";
        }
    }
}

void showVariants(const vector<CatalogEntry>& catalog) {
    for (const auto& item : catalog) {
        if (item.variantId != 0) {
            cout << "   " << item.variantId << "  " << item.model << " · " << item.color
                 << " · размер " << item.size << " · " << formatMoney(item.price)
                 << " · на складе " << item.stock << " шт.\n";
        }
    }
}

void inputCategory(Store& store) {
    Store updated = store;
    const Id id = addCategory(updated, readText("Название категории: "));
    saveChanges(store, updated);
    cout << "Категория №" << id << " добавлена.\n";
}

void inputProduct(Store& store) {
    showCategories(store);
    const Id categoryId = readNumber("Номер категории: ");
    Store updated = store;
    const Id id = addProduct(updated, categoryId, readText("Название модели: "));
    saveChanges(store, updated);
    cout << "Модель №" << id << " добавлена.\n";
}

void inputVariant(Store& store) {
    Id previous = 0;
    for (const auto& entry : getProductsByCategory(store)) {
        if (entry.productId != previous) {
            cout << "   " << entry.productId << "  " << entry.model << " · " << entry.category << '\n';
            previous = entry.productId;
        }
    }
    const Id productId = readNumber("Номер модели: ");
    const string color = readText("Цвет: ");
    const string size = readText("Размер: ");
    Store updated = store;
    const Id id = addVariant(updated, productId, color, size, readPrice());
    saveChanges(store, updated);
    cout << "Вариант №" << id << " добавлен.\n";
}

// -----------------------------------------------------------------------------
// 2. Адриана — покупатели и доступ к оформлению
// -----------------------------------------------------------------------------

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

const Customer& requireCustomer(const Store& store, Id customerId) {
    const Customer* customer = findById(store.customers, customerId);
    if (!customer) throw runtime_error("Покупатель не найден.");
    return *customer;
}

// Номер из списка понадобится для оформления покупки и поиска её в истории.
void showCustomers(const Store& store) {
    const auto& customers = store.customers;
    if (customers.empty()) {
        cout << "Покупателей пока нет.\n";
    }
    for (const Customer& customer : customers) {
        cout << "№" << customer.id << " · " << customer.name << " · " << customer.email << '\n';
    }
}

Id registerCustomer(Store& store) {
    cout << "\nGUCCI  /  Регистрация покупателя\n"
         << "Введите имя и почту для карточки покупателя. / — в главное меню.\n";
    const string name = readText("Имя: ");
    for (;;) {
        const string email = readText("Электронная почта: ");
        try {
            Store updated = store;
            const Id id = addCustomer(updated, name, email);
            saveChanges(store, updated);
            cout << "Покупатель №" << id << " зарегистрирован.\n";
            return id;
        } catch (const domain_error& error) {
            cout << error.what() << '\n';
        }
    }
}

Id chooseCustomer(Store& store) {
    if (store.customers.empty()) return registerCustomer(store);
    showCustomers(store);
    for (;;) {
        const Id id = readNumber("Номер покупателя (0 — регистрация, / — отмена): ");
        if (id == 0) return registerCustomer(store);
        if (findById(store.customers, id)) return id;
        cout << "Покупатель не найден. Выберите номер из списка.\n";
    }
}

// -----------------------------------------------------------------------------
// 3. Саша — корзина, заказы и история покупателя
// -----------------------------------------------------------------------------

namespace {
vector<CartItem> combineCart(const vector<CartItem>& cart) {
    if (cart.empty()) {
        throw invalid_argument("Корзина пуста.");
    }
    vector<CartItem> positions;
    for (const CartItem& item : cart) {
        if (item.variantId <= 0 || item.quantity <= 0) {
            throw invalid_argument("Укажите номер варианта и положительное количество.");
        }
        // Держим строки по номеру варианта, как в чеке и складском журнале.
        auto row = positions.begin();
        while (row != positions.end() && row->variantId < item.variantId) ++row;
        if (row == positions.end() || row->variantId != item.variantId) {
            positions.insert(row, item);
        } else {
            Quantity& quantity = row->quantity;
            if (item.quantity > numeric_limits<Quantity>::max() - quantity) {
                throw overflow_error("Количество товара слишком велико.");
            }
            quantity += item.quantity;
        }
    }
    return positions;
}

} // namespace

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

const CatalogEntry* findVariant(const vector<CatalogEntry>& catalog, Id id) {
    for (const CatalogEntry& entry : catalog) {
        if (entry.variantId == id) {
            return &entry;
        }
    }
    return nullptr;
}

bool hasStock(const vector<CatalogEntry>& catalog) {
    for (const CatalogEntry& entry : catalog) {
        if (entry.stock > 0) {
            return true;
        }
    }
    return false;
}

// Количество в корзине проверяем перед изменением строки.
void changeCart(vector<CartItem>& cart, const CatalogEntry& item, Quantity quantity, bool adding) {
    if (quantity == 0) throw invalid_argument("Количество должно быть больше нуля.");
    auto row = cart.begin();
    while (row != cart.end() && row->variantId != item.variantId) ++row;
    const Quantity current = row == cart.end() ? 0 : row->quantity;
    if (adding) {
        if (quantity > item.stock - current) {
            throw runtime_error("Недостаточно товара для варианта №" + to_string(item.variantId) +
                                ". Можно добавить: " + to_string(item.stock - current) + ".");
        }
        if (row == cart.end()) cart.push_back({item.variantId, quantity});
        else row->quantity += quantity;
    } else {
        if (quantity > current) throw runtime_error("В корзине нет такого количества.");
        row->quantity -= quantity;
        if (row->quantity == 0) cart.erase(row);
    }
}

Money cartTotal(const vector<CatalogEntry>& catalog, const vector<CartItem>& cart) {
    Money total = 0;
    for (const CartItem& line : cart) {
        const CatalogEntry& item = *findVariant(catalog, line.variantId);
        addToTotal(total, checkedLineTotal(line.quantity, item.price));
    }
    return total;
}

void showCart(const vector<CatalogEntry>& catalog, const vector<CartItem>& cart, Money total) {
    cout << "\n=== КОРЗИНА ===\n";
    if (cart.empty()) cout << "Корзина пуста.\n";
    for (const CartItem& line : cart) {
        const CatalogEntry& item = *findVariant(catalog, line.variantId);
        cout << "№" << line.variantId << " · " << item.model << " · " << item.color << " · " << item.size
             << " × " << line.quantity << " — " << formatMoney(checkedLineTotal(line.quantity, item.price)) << '\n';
    }
    cout << "Итого: " << formatMoney(total) << '\n';
}

void checkout(Store& store) {
    const auto catalog = getProductsByCategory(store);
    if (!hasStock(catalog)) {
        cout << "На складе нет товаров для продажи. Примите товар через пункт 7.\n";
        return;
    }
    const Id customerId = chooseCustomer(store);
    cout << "\nПокупатель: " << requireCustomer(store, customerId).name << '\n';
    showVariants(catalog);

    vector<CartItem> cart;
    for (;;) {
        const Money total = cartTotal(catalog, cart);
        showCart(catalog, cart, total);
        cout << "1. Добавить товар\n2. Убрать товар\n3. Оформить покупку\n"
             << "4. Показать каталог\n0. Отмена\n";
        const Id choice = readNumber("Выбор в корзине: ");
        if (choice == 0) return;
        if (choice == 4) {
            showVariants(catalog);
            continue;
        }
        if (choice == 3) {
            if (cart.empty()) {
                cout << "Сначала добавьте товар.\n";
                continue;
            }
            const Id orderId = createOrder(store, customerId, cart, total);
            cout << "\nПокупка №" << orderId << " оформлена.\n";
            showAndSaveReceipt(store, orderId);
            return;
        }
        if (choice != 1 && choice != 2) {
            cout << "Выберите пункт от 0 до 4.\n";
            continue;
        }
        const Id id = readNumber("Номер варианта: ");
        const CatalogEntry* item = findVariant(catalog, id);
        if (!item || id == 0) {
            cout << "Такого варианта нет. Пункт 4 покажет каталог.\n";
            continue;
        }
        const Quantity quantity = readNumber("Количество, шт.: ");
        try {
            // Оставляем старую корзину, если новая сумма не помещается в Money.
            auto updated = cart;
            changeCart(updated, *item, quantity, choice == 1);
            cartTotal(catalog, updated);
            cart.swap(updated);
        } catch (const exception& error) {
            cout << error.what() << '\n';
        }
    }
}

// Сначала находим покупки одного клиента, затем выводим дату и сумму каждой.
void showHistory(const Store& store) {
    showCustomers(store);
    const auto orders = getCustomerOrders(store, readNumber("Номер покупателя: "));
    if (orders.empty()) {
        cout << "Покупок пока нет.\n";
    }
    for (const OrderSummary& order : orders) {
        cout << "Покупка №" << order.id << " · " << order.date << " · " << formatMoney(order.total) << '\n';
    }
}

// -----------------------------------------------------------------------------
// 4. Софа — склад и журнал движений
// -----------------------------------------------------------------------------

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

void recordReceipt(Store& store, Id variantId, Quantity quantity) {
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

Quantity getStock(const Store& store, Id variantId) {
    const Variant* variant = findById(store.variants, variantId);
    if (!variant) throw runtime_error("Вариант товара не найден.");
    return variant->stock;
}

void recordSale(Store& store, Id orderId, Id variantId, Quantity quantity) {
    requireQuantity(quantity);
    if (orderId <= 0) throw invalid_argument("Укажите номер покупки.");
    if (!changeStock(store, variantId, -quantity, "sale", orderId)) {
        throw runtime_error("Недостаточно товара для варианта №" + to_string(variantId) +
                            ". В наличии: " + to_string(getStock(store, variantId)) + ".");
    }
}

vector<StockMovement> getStockMovements(const Store& store, Id variantId) {
    vector<StockMovement> movements;
    for (const StockMovement& movement : store.movements) {
        if (variantId == 0 || movement.variantId == variantId) movements.push_back(movement);
    }
    return movements;
}

void updateStock(Store& store, bool receiving) {
    showVariants(getProductsByCategory(store));
    const Id variantId = readNumber("Номер варианта: ");
    const Quantity quantity = readNumber("Количество: ");
    if (receiving) {
        receiveStock(store, variantId, quantity);
    } else if (!writeOffStock(store, variantId, quantity)) {
        cout << "Недостаточно товара для списания.\n";
        return;
    }
    cout << "Движение записано. Остаток: " << getStock(store, variantId) << " шт.\n";
}

void showStock(const Store& store) {
    showVariants(getProductsByCategory(store));
    const Quantity stock = getStock(store, readNumber("Номер варианта: "));
    cout << "Остаток: " << stock << " шт.\n";
}

void showMovements(const Store& store) {
    showVariants(getProductsByCategory(store));
    const auto movements = getStockMovements(store, readNumber("Номер варианта (0 — все): "));
    if (movements.empty()) {
        cout << "Движений товара пока нет.\n";
    }
    // Ручные движения показываем без номера заказа; у продажи есть связь с покупкой.
    for (const StockMovement& movement : movements) {
        const char* kind = movement.kind == "receipt" ? "Приход" :
                           movement.kind == "write_off" ? "Списание" : "Продажа";
        cout << movement.date << " · вариант №" << movement.variantId << " · " << kind
                  << " (" << showpos << movement.delta << noshowpos << " шт.) · "
                  << movement.before << " → " << movement.after;
        if (movement.orderId != 0) {
            cout << " · покупка №" << movement.orderId;
        }
        cout << '\n';
    }
}

// -----------------------------------------------------------------------------
// 5. Адам — отчеты и чеки
// -----------------------------------------------------------------------------

// Остаток от деления — копейки; сохраняем две цифры, даже если их меньше десяти.
string formatMoney(Money amount) {
    string kopecks = to_string(amount % 100);
    if (kopecks.size() == 1) kopecks = "0" + kopecks;
    return to_string(amount / 100) + "," + kopecks + " ₽";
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
    return saveText(path, "STORE 1\n\n" + storeTables(store));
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

// Общий путь для нового и повторного чека: результат записи файла не меняет заказ.
void showAndSaveReceipt(const Store& store, Id orderId) {
    const string path = "receipts/receipt_" + to_string(orderId) + ".txt";
    string receipt;
    const bool saved = saveReceipt(store, orderId, path, receipt);
    cout << receipt;
    if (saved) {
        cout << "Чек сохранён в " << path << '\n';
    } else {
        cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

void showReceipts(const Store& store) {
    const auto recent = getRecentReceipts(store, 8);
    if (recent.empty()) {
        cout << "Чеков пока нет. Чтобы оформить первую продажу, введите 10.\n";
        return;
    }
    cout << "\n=== ПОСЛЕДНИЕ ЧЕКИ ===\n";
    for (const auto& receipt : recent) {
        cout << "№" << receipt.id << " · " << receipt.customer << " · " << receipt.date
             << " · " << formatMoney(receipt.total) << '\n';
    }
    showAndSaveReceipt(store, readNumber("Номер чека (можно ввести и более ранний): "));
}

// -----------------------------------------------------------------------------
// Главное меню и запуск
// -----------------------------------------------------------------------------

void showMenu() {
    cout << "\n=== МАГАЗИН GUCCI ===\n"
         << "Каталог: 1. Добавить категорию · 2. Добавить модель · 3. Добавить вариант · 4. Посмотреть товары\n"
         << "Покупатели: 5. Регистрация · 6. Список покупателей\n"
         << "Склад: 7. Приход · 8. Списание · 9. Остаток · 13. Журнал\n"
         << "Продажи: 10. Новая покупка · 11. История · 12. Чеки\n"
         << "14. Выгрузить shop.txt · 0. Выход\n";
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        Store store = loadStore();
        ensureStarterCatalog(store);
        for (;;) {
            showMenu();
            try {
                switch (readNumber("Ваш выбор: ")) {
                    case 0: return 0;
                    case 1: inputCategory(store); break;
                    case 2: inputProduct(store); break;
                    case 3: inputVariant(store); break;
                    case 4: showCatalog(store); break;
                    case 5: registerCustomer(store); break;
                    case 6: showCustomers(store); break;
                    case 7: updateStock(store, true); break;
                    case 8: updateStock(store, false); break;
                    case 9: showStock(store); break;
                    case 10: checkout(store); break;
                    case 11: showHistory(store); break;
                    case 12: showReceipts(store); break;
                    case 13: showMovements(store); break;
                    case 14:
                        cout << (exportShop(store, "shop.txt") ? "Выгрузка сохранена в shop.txt.\n"
                                                              : "Не удалось записать shop.txt.\n");
                        break;
                    default: cout << "Выберите пункт от 0 до 14.\n";
                }
            } catch (const BackToMenu&) {
                continue;
            } catch (const exception& error) {
                cerr << "Ошибка: " << error.what() << '\n';
            }
        }
    } catch (const EndOfInput&) {
        return 0;
    } catch (const exception& error) {
        cerr << "Ошибка запуска: " << error.what() << '\n';
        return 1;
    }
}
