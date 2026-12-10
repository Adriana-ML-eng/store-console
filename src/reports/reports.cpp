#include "reports.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"

#include <iomanip>
#include <sstream>

using namespace std;

// Остаток от деления — копейки; сохраняем две цифры, даже если их меньше десяти.
string formatMoney(Money amount) {
    ostringstream result;
    result << amount / 100 << ',' << setfill('0') << setw(2) << amount % 100 << " ₽";
    return result.str();
}

// Используем данные завершённой покупки, чтобы поздние поставки не изменили остатки в чеке.
void writeReceipt(ostream& out, const Store& store, Id orderId) {
    const Order order = getOrder(store, orderId);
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

bool saveReceipt(const Store& store, Id orderId, const filesystem::path& path, ostream* display) {
    ostringstream receipt;
    writeReceipt(receipt, store, orderId);
    // На экран и в файл отправляется один и тот же подготовленный текст.
    const string text = receipt.str();
    // При вызове из меню display указывает на cout. Можно передать nullptr, чтобы сохранить чек только в файл.
    if (display) {
        *display << text;
    }
    return saveText(path, text);
}

bool exportShop(const Store& store, const filesystem::path& path) {
    ostringstream exportText;
    exportText << "STORE 1\n\n";
    writeTables(exportText, store);
    return saveText(path, exportText.str());
}
