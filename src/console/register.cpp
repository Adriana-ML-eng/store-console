#include "register.hpp"
#include "menu.hpp"
#include "terminal.hpp"
#include "../reports/reports.hpp"

#include <algorithm>
#include <iostream>
#include <limits>

using namespace std;

namespace {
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
        clearScreen();
        cout << "  " << highlight() << title << endHighlight() << "\n\n";
        for (int i = first; i < min(static_cast<int>(labels.size()), first + rows); ++i) {
            cout << (i == selected ? highlight() : "") << (i == selected ? "  ▸ " : "    ")
                 << cell(labels[i], max(1, min(76, size.columns - 6))) << endHighlight() << '\n';
        }
        cout << "\n  ↑ ↓  выбрать    Enter  открыть    Esc  назад" << flush;
        const int key = readKey();
        if (key == back || isExitKey(key)) return nullopt;
        if (isEnterKey(key)) return selected;
        if (key == up || key == down) moveSelection(selected, key, static_cast<int>(labels.size()));
    }
}

string itemName(const CatalogEntry& e) { return e.model + " · " + e.color + " · " + e.size; }
enum class Focus { catalog, cart, actions };

struct BasketLine {
    int productIndex;
    Quantity quantity;
};

struct Basket {
    // Порядок позиций совпадает с порядком товаров в каталоге.
    vector<BasketLine> lines;
    Money total = 0;

    string change(int productIndex, const CatalogEntry& item, bool add) {
        size_t row = 0;
        while (row < lines.size() && lines[row].productIndex < productIndex) {
            ++row;
        }
        const bool inBasket = row < lines.size() && lines[row].productIndex == productIndex;
        if (add) {
            const Quantity quantity = inBasket ? lines[row].quantity : 0;
            if (quantity >= item.stock) return "Достигнут остаток на складе.";
            if (item.price > numeric_limits<Money>::max() - total) return "Сумма превышает допустимую.";
            if (inBasket) {
                ++lines[row].quantity;
            } else {
                lines.insert(lines.begin() + row, {productIndex, 1});
            }
            total += item.price;
        } else if (inBasket) {
            --lines[row].quantity;
            total -= item.price;
            if (lines[row].quantity == 0) {
                lines.erase(lines.begin() + row);
            }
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

string productRow(const vector<CatalogEntry>& products, int index, const Selection& sel) {
    if (index >= static_cast<int>(products.size())) return {};
    const string marker = index == sel.product && sel.focus == Focus::catalog ? "▸ " : "  ";
    return marker + itemName(products[index]);
}

string basketRow(const vector<CatalogEntry>& products, const Basket& basket, int index,
                 const Selection& sel) {
    if (basket.lines.empty() && index == 0) return "Корзина пуста";
    if (index >= static_cast<int>(basket.lines.size())) return {};

    const BasketLine& line = basket.lines[index];
    const CatalogEntry& item = products[line.productIndex];
    const string marker = index == sel.line && sel.focus == Focus::cart ? "▸ " : "  ";
    return marker + to_string(line.quantity) + " × " + formatMoney(item.price) + "  " + itemName(item);
}

void drawSale(const Customer& buyer, const vector<CatalogEntry>& products, const Basket& basket,
              const Selection& sel, const string& notice) {
    const auto size = screenSize();
    const bool wide = size.columns >= 72;
    const int width = max(12, min(116, size.columns - 4));
    const int leftWidth = wide ? width / 2 : width;
    const int rightWidth = wide ? width - leftWidth - 3 : width;
    const int rows = clamp((size.rows - 12) / (wide ? 1 : 2), 1, 10);
    const int firstProduct = windowStart(sel.product, static_cast<int>(products.size()), rows);
    const int firstLine = windowStart(sel.line, static_cast<int>(basket.lines.size()), rows);
    clearScreen();
    cout << "  " << highlight() << "GUCCI  /  КАССА" << endHighlight() << "   /   Новая продажа\n  "
         << cell("Покупатель: " + buyer.name, width) << "\n\n  " << cell(sel.focus == Focus::catalog ? "▸ ТОВАРЫ" : "ТОВАРЫ", leftWidth);
    if (wide) cout << " │ " << (sel.focus == Focus::cart ? "▸ КОРЗИНА" : "КОРЗИНА");
    cout << '\n';
    for (int row = 0; row < rows; ++row) {
        cout << "  " << cell(productRow(products, firstProduct + row, sel), leftWidth);
        if (wide) cout << " │ " << cell(basketRow(products, basket, firstLine + row, sel), rightWidth);
        cout << '\n';
    }
    if (!wide) {
        cout << (sel.focus == Focus::cart ? "  ▸ КОРЗИНА\n" : "  КОРЗИНА\n");
        for (int row = 0; row < rows; ++row) {
            cout << "  " << cell(basketRow(products, basket, firstLine + row, sel), rightWidth) << '\n';
        }
    }
    int productIndex = sel.product;
    if (sel.focus == Focus::cart && !basket.lines.empty()) {
        productIndex = basket.lines[sel.line].productIndex;
    }
    const CatalogEntry& item = products[productIndex];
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

optional<Sale> prepareRegisterSale(const vector<Customer>& customers,
                                   const vector<CatalogEntry>& catalog, int buyer) {
    MenuScreen screen;
    if (!screen.active) return nullopt;
    vector<string> names;
    for (const auto& c : customers) names.push_back(c.name + " · " + c.email);
    vector<CatalogEntry> products;
    for (const auto& item : catalog) if (item.variantId != 0) products.push_back(item);
    if (products.empty()) return nullopt;
    Basket basket;
    Selection sel;
    string notice;
    for (;;) {
        sel.line = min(sel.line, max(0, static_cast<int>(basket.lines.size()) - 1));
        drawSale(customers[buyer], products, basket, sel, notice);
        const int key = readKey();
        notice.clear();
        if (isExitKey(key)) return nullopt;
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
        } else if (sel.focus == Focus::actions && isEnterKey(key)) {
            if (sel.action == 2) return nullopt;
            if (sel.action == 1) {
                if (auto changed = pick("Сменить покупателя", names, buyer)) buyer = *changed;
            } else if (basket.lines.empty()) {
                notice = "Добавьте хотя бы один товар.";
            } else {
                Sale sale{customers[buyer].id, {}, basket.total};
                for (const BasketLine& line : basket.lines) {
                    sale.cart.push_back({products[line.productIndex].variantId, line.quantity});
                }
                return sale;
            }
        } else if (sel.focus != Focus::actions) {
            const bool inCart = sel.focus == Focus::cart;
            if (inCart && basket.lines.empty()) continue;
            if (key == up || key == down) {
                moveSelection(inCart ? sel.line : sel.product, key,
                              static_cast<int>(inCart ? basket.lines.size() : products.size()));
            } else if (isEnterKey(key) || key == '+' || key == '-' || key == '=') {
                const int index = inCart ? basket.lines[sel.line].productIndex : sel.product;
                // Enter добавляет товар в каталоге и убирает его в корзине.
                const bool add = key == '+' || key == '=' || (isEnterKey(key) && !inCart);
                notice = basket.change(index, products[index], add);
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
