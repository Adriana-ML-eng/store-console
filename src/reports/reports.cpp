#include "reports.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"
#include "../customers/customers.hpp"

#include <iomanip>
#include <sstream>

using namespace std;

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
    exportText << storeTables(store);
    return saveText(path, exportText.str());
}
