#include "reports.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace {
bool saveText(const std::filesystem::path& path, const std::string& content) {
    namespace fs = std::filesystem;
    std::error_code error;
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), error);
        if (error) {
            return false;
        }
    }

    // Резервируем временную папку рядом с файлом, чтобы запись оставалась атомарной.
    auto staging = path;
    staging += ".tmp";
    if (!fs::create_directory(staging, error)) {
        return false;
    }
    const auto temporary = staging / "content";
    std::ofstream out(temporary, std::ios::binary);
    out << content;
    out.close();
    if (out) {
        fs::rename(temporary, path, error);
    }
    const bool saved = out && !error;
    std::error_code cleanupError;
    fs::remove(temporary, cleanupError);
    fs::remove(staging, cleanupError);
    return saved;
}

struct Section {
    const char* heading;
    const char* sql;
    const char* columnTypes;
};

void printSection(std::ostream& out, sqlite3* db, const Section& section) {
    out << '[' << section.heading << "]\n";
    Statement query(db, section.sql);
    while (query.next()) {
        for (int column = 0; section.columnTypes[column]; ++column) {
            if (column > 0) {
                out << '\t';
            }
            if (section.columnTypes[column] == 's') {
                out << std::quoted(query.text(column));
            } else {
                out << query.integer(column);
            }
        }
        out << '\n';
    }
    out << '\n';
}
} // namespace

std::string formatMoney(Money amount) {
    std::ostringstream result;
    result << amount / 100 << ',' << std::setfill('0') << std::setw(2) << amount % 100 << " ₽";
    return result.str();
}

void writeReceipt(std::ostream& out, sqlite3* db, Id orderId) {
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
    out << "Итого: " << formatMoney(orderTotal(order)) << '\n';
}

bool saveReceipt(sqlite3* db, Id orderId, const std::filesystem::path& path) {
    std::ostringstream receipt;
    writeReceipt(receipt, db, orderId);
    return saveText(path, receipt.str());
}

bool exportShop(sqlite3* db, const std::filesystem::path& path) {
    const Section sections[] = {
        {"categories: id, name", "SELECT id,name FROM categories ORDER BY id", "is"},
        {"products: id, category_id, model",
         "SELECT id,category_id,model FROM products ORDER BY id", "iis"},
        {"variants: id, product_id, color, size, price_kopecks, stock",
         "SELECT id,product_id,color,size,price,stock FROM variants ORDER BY id", "iissii"},
        {"customers: id, name, email", "SELECT id,name,email FROM customers ORDER BY id", "iss"},
        {"orders: id, customer_id, created_at",
         "SELECT id,customer_id,created_at FROM orders ORDER BY id", "iis"},
        {"order_items: order_id, variant_id, quantity, unit_price_kopecks",
         "SELECT order_id,variant_id,quantity,unit_price FROM order_items ORDER BY order_id,variant_id", "iiii"},
        {"stock_movements: id, variant_id, order_id_or_0, kind, delta, before, after, created_at",
         "SELECT id,variant_id,order_id,kind,delta,stock_before,stock_after,created_at FROM stock_movements ORDER BY id",
         "iiisiiis"},
    };
    std::ostringstream exportText;
    exportText << "STORE 1\n\n";
    Transaction snapshot(db, false);
    for (const auto& section : sections) {
        printSection(exportText, db, section);
    }
    snapshot.commit();
    return saveText(path, exportText.str());
}
