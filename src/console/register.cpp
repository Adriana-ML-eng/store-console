#include "register.hpp"
#include "menu.hpp"
#include "terminal.hpp"
#include "../reports/reports.hpp"

#include <algorithm>
#include <iostream>
#include <limits>

using namespace std;

namespace {
bool acceptKey(int key) { return key == '\r' || key == '\n'; }
bool cancelKey(int key) { return key == back || key == quit || key == 3 || key == 4 || key == 26; }

// Выравниваем русские подписи по символам UTF-8. Управляющие знаки из базы
// не должны перемещать курсор или разрывать строку экранной таблицы.
string cell(const string& value, int width) {
    string result;
    int used = 0;
    for (size_t i = 0; i < value.size() && used < width; ++used) {
        const auto start = i++;
        while (i < value.size() && (static_cast<unsigned char>(value[i]) & 0xc0) == 0x80) ++i;
        if (used == width - 1 && i < value.size()) result += "…";
        else if (static_cast<unsigned char>(value[start]) < 32 || value[start] == 127) result += ' ';
        else result.append(value, start, i - start);
    }
    if (used < width) result.append(width - used, ' ');
    return result;
}

int windowStart(int selected, int count, int rows) {
    return clamp(selected - rows / 2, 0, max(0, count - rows));
}

void moveSelection(int& selected, int key, int count) {
    if (count) selected = (selected + count + (key == down ? 1 : -1)) % count;
}

optional<int> pick(const string& title, const vector<string>& labels, int selected = 0) {
    if (labels.empty()) return nullopt;
    for (;;) {
        const auto size = screenSize();
        const int rows = max(1, size.rows - 7);
        const int first = windowStart(selected, static_cast<int>(labels.size()), rows);
        cout << "\033[H\033[2J  " << highlight() << title << endHighlight() << "\n\n";
        for (int i = first; i < min(static_cast<int>(labels.size()), first + rows); ++i) {
            cout << (i == selected ? highlight() : "") << (i == selected ? "  ▸ " : "    ")
                 << cell(labels[i], max(1, min(76, size.columns - 6))) << endHighlight() << '\n';
        }
        cout << "\n  ↑ ↓  выбрать    Enter  открыть    Esc  назад" << flush;
        const int key = readKey();
        if (cancelKey(key)) return nullopt;
        if (acceptKey(key)) return selected;
        if (key == up || key == down) moveSelection(selected, key, static_cast<int>(labels.size()));
    }
}

string itemName(const CatalogEntry& e) { return e.model + " · " + e.color + " · " + e.size; }
enum class Focus { catalog, cart, actions };

struct Basket {
    vector<Quantity> quantities;
    Money total = 0;

    string change(int index, const CatalogEntry& item, bool add) {
        auto& quantity = quantities[index];
        if (add) {
            if (quantity >= item.stock) return "Достигнут остаток на складе.";
            if (item.price > numeric_limits<Money>::max() - total) return "Сумма превышает допустимую.";
            ++quantity;
            total += item.price;
        } else if (quantity > 0) {
            --quantity;
            total -= item.price;
        }
        return {};
    }
};

struct Selection {
    Focus focus = Focus::catalog;
    int product = 0;
    int line = 0;
    int action = 0;
};

void drawSale(const Customer& buyer, const vector<CatalogEntry>& products, const Basket& basket,
              const vector<int>& lines, const Selection& sel, const string& notice) {
    const auto size = screenSize();
    const bool wide = size.columns >= 72;
    const int width = max(12, min(116, size.columns - 4));
    const int leftWidth = wide ? width / 2 : width;
    const int rightWidth = wide ? width - leftWidth - 3 : width;
    const int rows = clamp((size.rows - 12) / (wide ? 1 : 2), 1, 10);
    const int firstProduct = windowStart(sel.product, static_cast<int>(products.size()), rows);
    const int firstLine = windowStart(sel.line, static_cast<int>(lines.size()), rows);
    const auto productRow = [&](int row) {
        const int i = firstProduct + row;
        if (i >= static_cast<int>(products.size())) return string{};
        return string(i == sel.product && sel.focus == Focus::catalog ? "▸ " : "  ") + itemName(products[i]);
    };
    const auto cartRow = [&](int row) {
        const int i = firstLine + row;
        if (i >= static_cast<int>(lines.size())) return string(lines.empty() && row == 0 ? "Корзина пуста" : "");
        const int index = lines[i];
        const auto quantity = basket.quantities[index];
        return string(i == sel.line && sel.focus == Focus::cart ? "▸ " : "  ")
               + to_string(quantity) + " × " + formatMoney(products[index].price) + "  " + itemName(products[index]);
    };
    cout << "\033[H\033[2J  " << highlight() << "GUCCI  /  КАССА" << endHighlight() << "   /   Новая продажа\n  "
         << cell("Покупатель: " + buyer.name, width) << "\n\n  " << cell(sel.focus == Focus::catalog ? "▸ ТОВАРЫ" : "ТОВАРЫ", leftWidth);
    if (wide) cout << " │ " << (sel.focus == Focus::cart ? "▸ КОРЗИНА" : "КОРЗИНА");
    cout << '\n';
    for (int row = 0; row < rows; ++row) {
        cout << "  " << cell(productRow(row), leftWidth);
        if (wide) cout << " │ " << cell(cartRow(row), rightWidth);
        cout << '\n';
    }
    if (!wide) {
        cout << (sel.focus == Focus::cart ? "  ▸ КОРЗИНА\n" : "  КОРЗИНА\n");
        for (int row = 0; row < rows; ++row) cout << "  " << cell(cartRow(row), rightWidth) << '\n';
    }
    const auto& item = products[sel.focus == Focus::cart && !lines.empty() ? lines[sel.line] : sel.product];
    cout << "  " << formatMoney(item.price) << " / шт. · на складе " << item.stock
         << "\n  " << highlight() << "К оплате: " << formatMoney(basket.total) << endHighlight() << "\n\n  ";
    const char* actions[] = {"Оформить", "Сменить покупателя", "Отмена"};
    for (int i = 0; i < 3; ++i) {
        const bool active = sel.focus == Focus::actions && sel.action == i;
        if (active) cout << highlight() << "▸";
        cout << "[" << actions[i] << "] " << endHighlight();
    }
    cout << '\n';
    if (sel.focus == Focus::actions) cout << "  ← → выбор · Enter выполнить · Tab товары";
    else cout << "  ↑ ↓ выбор · ← → товары/корзина · Tab к оформлению\n  Enter "
              << (sel.focus == Focus::cart ? "убрать одну" : "добавить одну") << " · + / - количество";
    if (!notice.empty()) cout << "\n  " << cell(notice, width);
    cout << flush;
}
} // namespace

optional<int> chooseSaleCustomer(const vector<Customer>& customers) {
    MenuScreen screen;
    if (!screen.active) return nullopt;
    vector<string> names{"Зарегистрировать нового покупателя"};
    for (const auto& c : customers) names.push_back(c.name + " · " + c.email);
    return pick("GUCCI  /  Покупатель", names);
}

optional<Id> registerSale(sqlite3* db, const vector<Customer>& customers,
                          const vector<CatalogEntry>& catalog, int buyer) {
    MenuScreen screen;
    if (!screen.active) return nullopt;
    vector<string> names;
    for (const auto& c : customers) names.push_back(c.name + " · " + c.email);
    vector<CatalogEntry> products;
    for (const auto& item : catalog) if (item.variantId != 0) products.push_back(item);
    if (products.empty()) return nullopt;
    Basket basket{vector<Quantity>(products.size())};
    Selection sel;
    string notice;
    for (;;) {
        vector<int> lines;
        for (int i = 0; i < static_cast<int>(products.size()); ++i)
            if (basket.quantities[i]) lines.push_back(i);
        sel.line = min(sel.line, max(0, static_cast<int>(lines.size()) - 1));
        drawSale(customers[buyer], products, basket, lines, sel, notice);
        const int key = readKey();
        notice.clear();
        if (key == quit || key == 3 || key == 4 || key == 26) return nullopt;
        if (key == back) {
            if (sel.focus != Focus::catalog) { sel.focus = Focus::catalog; continue; }
            const auto previous = pick("Выберите покупателя", names, buyer);
            if (!previous) return nullopt;
            buyer = *previous;
        } else if (key == '\t') {
            sel.focus = sel.focus == Focus::actions ? Focus::catalog : Focus::actions;
            sel.action = 0;
        } else if (key == leftKey || key == rightKey) {
            if (sel.focus == Focus::actions) sel.action = (sel.action + (key == rightKey ? 1 : 2)) % 3;
            else sel.focus = key == rightKey ? Focus::cart : Focus::catalog;
        } else if (sel.focus == Focus::actions && acceptKey(key)) {
            if (sel.action == 2) return nullopt;
            if (sel.action == 1) {
                if (auto changed = pick("Сменить покупателя", names, buyer)) buyer = *changed;
            } else if (lines.empty()) {
                notice = "Добавьте хотя бы один товар.";
            } else {
                vector<CartItem> cart;
                for (int i : lines) cart.push_back({products[i].variantId, basket.quantities[i]});
                return createOrder(db, customers[buyer].id, cart, basket.total);
            }
        } else if (sel.focus != Focus::actions) {
            const bool inCart = sel.focus == Focus::cart;
            if (inCart && lines.empty()) continue;
            if (key == up || key == down) {
                moveSelection(inCart ? sel.line : sel.product, key,
                              static_cast<int>(inCart ? lines.size() : products.size()));
            } else if (acceptKey(key) || key == '+' || key == '-' || key == '=') {
                const int index = inCart ? lines[sel.line] : sel.product;
                notice = basket.change(index, products[index], acceptKey(key) ? !inCart : key != '-');
            }
        }
    }
}

optional<Id> chooseReceipt(const vector<ReceiptSummary>& receipts) {
    MenuScreen screen;
    if (!screen.active) return nullopt;
    vector<string> labels;
    for (const auto& r : receipts)
        labels.push_back("№" + to_string(r.id) + " · " + formatMoney(r.total) + " · " + r.customer + " · " + r.date);
    const auto choice = pick("Чеки покупок", labels);
    return choice ? optional<Id>(receipts[*choice].id) : nullopt;
}
