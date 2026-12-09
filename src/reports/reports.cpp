#include "reports.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

using namespace std;

namespace {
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

void printTable(ostream& out, sqlite3* db, const char* name, const char* sql) {
    Statement query(db, sql);
    // Заголовок строится по полям SELECT, включая их имена после AS.
    const int columns = query.columnCount();
    out << '[' << name << ": ";
    for (int column = 0; column < columns; ++column) {
        if (column > 0) {
            out << ", ";
        }
        out << query.columnName(column);
    }
    out << "]\n";
    // Текст заключаем в кавычки и экранируем, числовые поля сохраняем в исходных единицах.
    while (query.next()) {
        for (int column = 0; column < columns; ++column) {
            if (column > 0) {
                out << '\t';
            }
            if (query.isText(column)) {
                out << quoted(query.text(column));
            } else {
                out << query.integer(column);
            }
        }
        out << '\n';
    }
    out << '\n';
}
} // namespace

// Остаток от деления — копейки; сохраняем две цифры, даже если их меньше десяти.
string formatMoney(Money amount) {
    ostringstream result;
    result << amount / 100 << ',' << setfill('0') << setw(2) << amount % 100 << " ₽";
    return result.str();
}

// Используем данные завершённой покупки, чтобы поздние поставки не изменили остатки в чеке.
void writeReceipt(ostream& out, sqlite3* db, Id orderId) {
    const Order order = getOrder(db, orderId);
    out << "Чек покупки №" << order.id << '\n'
        << "Дата (UTC): " << order.date << "\nПокупатель: " << order.customer << "\n\n";
    for (const OrderLine& line : order.lines) {
        out << line.model << " · " << line.color << " · " << line.size
            << " (вариант №" << line.variantId << ")\n"
            << line.quantity << " шт. × " << formatMoney(line.unitPrice)
            << " = " << formatMoney(lineTotal(line)) << '\n'
            << "Остаток до → после: " << line.stockBefore << " → " << line.stockAfter << " шт.\n\n";
    }
    // Итог сначала вычисляется в копейках; formatMoney добавляет запятую и знак рубля только при выводе.
    out << "Итого: " << formatMoney(orderTotal(order)) << '\n';
}

bool saveReceipt(sqlite3* db, Id orderId, const filesystem::path& path, ostream* display) {
    ostringstream receipt;
    writeReceipt(receipt, db, orderId);
    // На экран и в файл отправляется один и тот же подготовленный текст.
    const string text = receipt.str();
    // При вызове из меню display указывает на cout. Можно передать nullptr, чтобы сохранить чек только в файл.
    if (display) {
        *display << text;
    }
    return saveText(path, text);
}

bool exportShop(sqlite3* db, const filesystem::path& path) {
    ostringstream exportText;
    exportText << "STORE 1\n\n";
    // Все разделы выгрузки отражают один момент, даже если параллельно оформляется заказ.
    Transaction snapshot(db, false);
    printTable(exportText, db, "categories", "SELECT id, name FROM categories ORDER BY id");
    printTable(exportText, db, "products", "SELECT id, category_id, model FROM products ORDER BY id");
    printTable(exportText, db, "variants", R"sql(
        SELECT id, product_id, color, size, price AS price_kopecks, stock FROM variants ORDER BY id
    )sql");
    printTable(exportText, db, "customers", "SELECT id, name, email FROM customers ORDER BY id");
    printTable(exportText, db, "orders", "SELECT id, customer_id, created_at FROM orders ORDER BY id");
    printTable(exportText, db, "order_items", R"sql(
        SELECT order_id, variant_id, quantity, unit_price AS unit_price_kopecks
        FROM order_items ORDER BY order_id, variant_id
    )sql");
    // В файле для ручных движений пишем номер заказа 0. В самой базе ссылка по-прежнему хранится как NULL.
    printTable(exportText, db, "stock_movements", R"sql(
        SELECT id, variant_id, coalesce(order_id, 0) AS order_id_or_0, kind, delta,
               stock_before AS before, stock_after AS after, created_at
        FROM stock_movements ORDER BY id
    )sql");
    // Снимок целиком собран в памяти: завершаем чтение базы до записи на диск.
    snapshot.commit();
    return saveText(path, exportText.str());
}
