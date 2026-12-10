#include "database.hpp"

#include <filesystem>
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
    ostringstream text;
    text << "SHOP_DATA 1 " << updated.catalogVersion << '\n';
    text << storeTables(updated);
    text << "END\n";
    if (!saveText(dataFile, text.str())) {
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
