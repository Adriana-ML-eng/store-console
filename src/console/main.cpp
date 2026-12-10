#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"
#include "../reports/reports.hpp"
#include "../stock/stock.hpp"
#include "terminal.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace std;

namespace {
const char* highlight();
const char* endHighlight();

// Ввод чисел и цен
Id parseNumber(const string& input) {
    if (input.empty()) {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    Id value = 0;
    for (char symbol : input) {
        if (symbol < '0' || symbol > '9') {
            throw invalid_argument("Введите целое неотрицательное число.");
        }
        const int digit = symbol - '0';
        // Проверяем, поместится ли число после добавления цифры справа.
        if (value > (numeric_limits<Id>::max() - digit) / 10) {
            throw invalid_argument("Введите целое неотрицательное число.");
        }
        value = value * 10 + digit;
    }
    return value;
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

// Главное меню
using namespace std;

struct Action {
    const char* label;
    const char* section;
};

constexpr int more = -1;
struct Shortcut {
    int number;
    const char* hint;
};

constexpr Shortcut home[] = {
    {10, "Выбрать покупателя и собрать корзину"},
    {12, "Найти покупку и открыть её чек"},
    {4, "Посмотреть товары, цены и остатки"},
    {more, "Каталог, клиенты, склад и отчёты"},
    {0, "Закрыть магазин"},
};
// Индекс совпадает с номером команды в runCommand.
constexpr Action actions[] = {
    {"Выход", ""},
    {"Добавить категорию", "Каталог"},
    {"Добавить модель", "Каталог"},
    {"Добавить вариант", "Каталог"},
    {"Посмотреть каталог", "Каталог"},
    {"Зарегистрировать покупателя", "Покупатели"},
    {"Список покупателей", "Покупатели"},
    {"Принять товар", "Склад"},
    {"Списать товар", "Склад"},
    {"Проверить остаток", "Склад"},
    {"Новая продажа", "Касса"},
    {"История покупателя", "Касса"},
    {"Чеки покупок", "Касса"},
    {"Журнал движений", "Склад"},
    {"Выгрузить shop.txt", "Отчёты"},
};
constexpr int actionCount = sizeof(actions) / sizeof(actions[0]);
constexpr int shortcutCount = sizeof(home) / sizeof(home[0]);

constexpr Action allActions = {"Все операции", "Каталог, клиенты, склад и отчёты"};

int menuSize(bool expanded) {
    return expanded ? actionCount - 1 : shortcutCount;
}

int actionNumber(bool expanded, int index) {
    return expanded ? index + 1 : home[index].number;
}

const Action& actionFor(int number) {
    return number == more ? allActions : actions[number];
}

bool useColor() {
    static const bool enabled = hasInteractiveMenu() && !getenv("NO_COLOR");
    return enabled;
}

void draw(int selected, bool expanded, bool emptyCatalog,
          const string& digits, const string& message) {
    clearScreen();
    cout << "\n  " << highlight() << "GUCCI" << endHighlight()
         << "   /   " << (expanded ? "Все операции" : "Касса") << "\n"
         << "  ────────────────────────────────────────\n\n";
    const int size = menuSize(expanded);
    const int start = clamp(selected - 3, 0, max(0, size - 7));
    for (int i = start; i < min(size, start + 7); ++i) {
        const bool current = i == selected;
        cout << "  ";
        if (current && useColor()) cout << "\033[30;106m";
        cout << (current ? " ▸ " : "   ");
        const int number = actionNumber(expanded, i);
        if (expanded) cout << number << "  ";
        cout << actionFor(number).label << (current ? "  " : "") << (current ? endHighlight() : "") << '\n';
    }
    cout << "\n  " << (expanded ? actionFor(actionNumber(true, selected)).section : home[selected].hint);
    if (expanded) cout << "  ·  " << selected + 1 << " из " << size;
    if (!expanded && emptyCatalog) cout << "\n  Каталог пуст. Начните с операции 1.";
    cout << "\n\n  ↑ ↓  выбрать    Enter  открыть\n  "
         << (expanded ? "Esc  назад" : "?  все операции") << "    0  выход\n";
    if (!digits.empty()) cout << "\n  Номер операции: " << digits << "  ↵";
    if (!message.empty()) cout << "\n  " << message;
    cout << flush;
}

const char* highlight() { return useColor() ? "\033[1;36m" : ""; }
const char* endHighlight() { return useColor() ? "\033[0m" : ""; }

int chooseAction(bool emptyCatalog) {
    MenuScreen screen;
    if (!screen.active) return 0;
    bool expanded = false;
    int selected = 0;
    std::string digits, message;
    for (;;) {
        draw(selected, expanded, emptyCatalog, digits, message);
        const int key = readKey();
        const int size = menuSize(expanded);
        message.clear();
        if (isExitKey(key)) return 0;
        if (key == up || key == down) {
            selected = (selected + (key == down ? 1 : size - 1)) % size;
            digits.clear();
        } else if (key >= '0' && key <= '9') {
            if (digits.size() < 2) digits += static_cast<char>(key);
        } else if (key == 8 || key == 127) {
            if (!digits.empty()) digits.pop_back();
        } else if (key == back || key == '/' || key == '?') {
            expanded = key == '?';
            selected = 0;
            digits.clear();
        } else if (isEnterKey(key)) {
            const int action = digits.empty() ? actionNumber(expanded, selected) : std::stoi(digits);
            digits.clear();
            if (action == more) {
                expanded = true;
                selected = 0;
            } else if (action < actionCount) {
                return action;
            } else {
                message = "Введите номер от 0 до 14.";
            }
        }
    }
}

void showTextMenu(bool expanded = false) {
    cout << "\n" << (expanded ? "ВСЕ ОПЕРАЦИИ" : "GUCCI  /  КАССА")
         << "\n────────────────────────────────────────────────\n";
    for (int i = 0; i < menuSize(expanded); ++i) {
        const int number = actionNumber(expanded, i);
        const auto& action = actionFor(number);
        cout << "  ";
        if (number == more) cout << '?';
        else if (!expanded && number == 10) cout << "Enter";
        else cout << number;
        cout << "  " << action.label;
        if (expanded) cout << " · " << action.section;
        cout << '\n';
    }
    if (expanded) cout << "\nВведите номер операции. Внутри операции / вернёт в меню.\n";
}

// Экран продажи
struct Sale {
    Id customerId = 0;
    std::vector<CartItem> cart;
    Money total = 0;
};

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

int pick(const string& title, const vector<string>& labels, int selected = 0) {
    if (labels.empty()) return -1;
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
        if (key == back || isExitKey(key)) return -1;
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

int chooseSaleCustomer(const vector<Customer>& customers) {
    MenuScreen screen;
    if (!screen.active) return -1;
    vector<string> names{"Зарегистрировать нового покупателя"};
    for (const auto& c : customers) names.push_back(c.name + " · " + c.email);
    return pick("GUCCI  /  Покупатель", names);
}

Sale prepareRegisterSale(const vector<Customer>& customers,
                                   const vector<CatalogEntry>& catalog, int buyer) {
    MenuScreen screen;
    if (!screen.active) return {};
    vector<string> names;
    for (const auto& c : customers) names.push_back(c.name + " · " + c.email);
    vector<CatalogEntry> products;
    for (const auto& item : catalog) if (item.variantId != 0) products.push_back(item);
    if (products.empty()) return {};
    Basket basket;
    Selection sel;
    string notice;
    for (;;) {
        sel.line = min(sel.line, max(0, static_cast<int>(basket.lines.size()) - 1));
        drawSale(customers[buyer], products, basket, sel, notice);
        const int key = readKey();
        notice.clear();
        if (isExitKey(key)) return {};
        if (key == back) {
            if (sel.focus != Focus::catalog) { sel.focus = Focus::catalog; continue; }
            const int previous = pick("Выберите покупателя", names, buyer);
            if (previous < 0) return {};
            buyer = previous;
        } else if (key == '\t') {
            sel.focus = sel.focus == Focus::actions ? Focus::catalog : Focus::actions;
            sel.action = 0;
        } else if (key == leftKey || key == rightKey) {
            if (sel.focus == Focus::actions) sel.action = (sel.action + (key == rightKey ? 1 : 2)) % 3;
            else sel.focus = key == rightKey ? Focus::cart : Focus::catalog;
        } else if (sel.focus == Focus::actions && isEnterKey(key)) {
            if (sel.action == 2) return {};
            if (sel.action == 1) {
                const int changed = pick("Сменить покупателя", names, buyer);
                if (changed >= 0) buyer = changed;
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

Id chooseReceipt(const vector<OrderSummary>& receipts) {
    MenuScreen screen;
    if (!screen.active) return 0;
    vector<string> labels;
    for (const auto& r : receipts)
        labels.push_back("№" + to_string(r.id) + " · " + formatMoney(r.total) + " · " + r.customer + " · " + r.date);
    const int choice = pick("Чеки покупок", labels);
    return choice >= 0 ? receipts[choice].id : 0;
}

// Команды магазина и запуск
struct BackToMenu {};

string readText(const char* prompt, bool allowEmpty = false) {
    cout << prompt << flush;
    string input = readLine();
    // Убираем пробелы только по краям: имя покупателя или модели может состоять из нескольких слов.
    const auto first = input.find_first_not_of(" \t\r");
    // npos означает, что поиск дошёл до конца строки. Такой ответ состоял только из пробелов.
    if (first == string::npos) {
        if (allowEmpty) return {};
        throw invalid_argument("Введите значение.");
    }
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

void showVariants(const vector<CatalogEntry>& catalog) {
    for (const auto& item : catalog) {
        if (item.variantId != 0) {
            cout << "   " << item.variantId << "  " << item.model << " · " << item.color
                 << " · размер " << item.size << " · " << formatMoney(item.price)
                 << " · на складе " << item.stock << " шт.\n";
        }
    }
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

// Общий путь для нового и повторного чека: результат записи файла не меняет заказ.
void showAndSaveReceipt(const Store& store, Id orderId) {
    const string path = "receipts/receipt_" + to_string(orderId) + ".txt";
    string receipt;
    const bool saved = saveReceipt(store, orderId, path, receipt);
    const auto total = receipt.rfind("\nИтого:");
    if (total == string::npos) {
        cout << receipt;
    } else {
        cout << receipt.substr(0, total + 1) << highlight() << receipt.substr(total + 1) << endHighlight();
    }
    if (saved) {
        cout << "Чек сохранён в " << path << '\n';
    } else {
        cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

Customer registerCustomer(Store& store) {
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
            return {id, name, email};
        } catch (const domain_error& error) {
            cout << error.what() << '\n';
        }
    }
}

const Customer* findCustomer(const vector<Customer>& customers, Id id) {
    for (const Customer& customer : customers) {
        if (customer.id == id) {
            return &customer;
        }
    }
    return nullptr;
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

Sale prepareTextSale(Store& store, const vector<Customer>& customers,
                               const vector<CatalogEntry>& catalog) {
    Id customerId;
    if (customers.empty()) {
        customerId = registerCustomer(store).id;
    } else {
        cout << "1. Выберите покупателя\n";
        for (const auto& customer : customers) {
            cout << "   " << customer.id << "  " << customer.name << " · " << customer.email << '\n';
        }
        for (;;) {
            customerId = readNumber("Номер покупателя > ");
            const Customer* buyer = findCustomer(customers, customerId);
            if (buyer != nullptr) {
                cout << "\n2. Соберите корзину. Покупатель: " << buyer->name << '\n';
                break;
            }
            cout << "Выберите номер покупателя из списка или введите / для отмены.\n";
        }
    }

    showVariants(catalog);

    Sale sale{customerId, {}};
    for (;;) {
        const Id id = readNumber(sale.cart.empty() ? "Номер товара > " :
                                 "Следующий товар или 0 — подтвердить покупку > ");
        if (id == 0) {
            if (sale.cart.empty()) {
                cout << "Корзина пуста. Продажа отменена.\n";
                return {};
            }
            return sale;
        }
        const CatalogEntry* item = findVariant(catalog, id);
        if (item == nullptr) {
            cout << "Такого номера в списке нет. Выберите товар ещё раз.\n";
            continue;
        }
        cout << item->model << " · " << item->color << " · размер " << item->size << '\n';
        const Quantity quantity = readNumber("Количество, шт. > ");
        if (quantity == 0) {
            cout << "Количество должно быть больше нуля. Выберите товар ещё раз.\n";
            continue;
        }
        if (quantity > (numeric_limits<Money>::max() - sale.total) / item->price) {
            cout << "Сумма слишком велика. Выберите меньшее количество.\n";
            continue;
        }
        sale.cart.push_back({id, quantity});
        sale.total += quantity * item->price;
        cout << "Добавлено: " << item->model << " × " << quantity << ". В корзине на "
             << highlight() << formatMoney(sale.total) << endHighlight() << ".\n";
    }
}

Sale chooseRegisterSale(Store& store, vector<Customer>& customers,
                                  const vector<CatalogEntry>& catalog) {
    const int selected = customers.empty() ? 0 : chooseSaleCustomer(customers);
    if (selected < 0) return {};
    int buyer = selected - 1;
    if (selected == 0) {
        buyer = static_cast<int>(customers.size());
        customers.push_back(registerCustomer(store));
    }
    return prepareRegisterSale(customers, catalog, buyer);
}

void checkout(Store& store) {
    auto customers = store.customers;
    const auto catalog = getProductsByCategory(store);
    if (!hasStock(catalog)) {
        cout << "На складе нет товаров для продажи. Добавьте товар через каталог (?), затем оформите приход (7).\n";
        return;
    }

    const auto sale = hasInteractiveMenu() ? chooseRegisterSale(store, customers, catalog)
                                           : prepareTextSale(store, customers, catalog);
    if (sale.cart.empty()) {
        if (hasInteractiveMenu()) throw BackToMenu{};
        return;
    }
    const Id orderId = createOrder(store, sale.customerId, sale.cart, sale.total);
    cout << "\nПокупка №" << orderId << " оформлена.\n";
    showAndSaveReceipt(store, orderId);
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

// Меню собирает параметры, а проверки и запись данных выполняет соответствующий модуль.
void runCommand(Store& store, Id choice) {
    switch (choice) {
        case 1: {
            Store updated = store;
            const Id id = addCategory(updated, readText("Название категории: "));
            saveChanges(store, updated);
            cout << "Категория №" << id << " добавлена.\n";
            break;
        }
        case 2: {
            showCategories(store);
            const Id categoryId = readNumber("Номер категории: ");
            Store updated = store;
            const Id id = addProduct(updated, categoryId, readText("Название модели: "));
            saveChanges(store, updated);
            cout << "Модель №" << id << " добавлена.\n";
            break;
        }
        case 3: {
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
            break;
        }
        case 4:
            showCatalog(store);
            break;
        case 5:
            registerCustomer(store);
            break;
        case 6:
            showCustomers(store);
            break;
        // У прихода и списания одинаковые вопросы. Номер команды определяет, прибавить количество или вычесть.
        case 7:
        case 8: {
            showVariants(getProductsByCategory(store));
            const Id variantId = readNumber("Номер варианта: ");
            const Quantity quantity = readNumber("Количество: ");
            if (choice == 7) {
                receiveStock(store, variantId, quantity);
            } else if (!writeOffStock(store, variantId, quantity)) {
                cout << "Недостаточно товара для списания.\n";
                break;
            }
            cout << "Движение записано. Остаток: " << getStock(store, variantId) << " шт.\n";
            break;
        }
        case 9: {
            showVariants(getProductsByCategory(store));
            const Quantity stock = getStock(store, readNumber("Номер варианта: "));
            cout << "Остаток: " << stock << " шт.\n";
            break;
        }
        case 10:
            checkout(store);
            break;
        case 11:
            showHistory(store);
            break;
        case 12: {
            const auto recent = getRecentReceipts(store, hasInteractiveMenu() ? -1 : 8);
            if (recent.empty()) {
                cout << "Чеков пока нет. Чтобы оформить первую продажу, введите 10.\n";
                break;
            }
            if (hasInteractiveMenu()) {
                const auto id = chooseReceipt(recent);
                if (!id) throw BackToMenu{};
                showAndSaveReceipt(store, id);
                break;
            }
            cout << "\nПОСЛЕДНИЕ ЧЕКИ\n";
            for (const auto& receipt : recent) {
                cout << "   " << receipt.id << "  " << receipt.customer << " · " << receipt.date
                     << " · " << formatMoney(receipt.total) << '\n';
            }
            showAndSaveReceipt(store, readNumber("Номер чека (можно ввести и более ранний) > "));
            break;
        }
        case 13:
            showMovements(store);
            break;
        case 14:
            cout << (exportShop(store, "shop.txt") ? "Выгрузка сохранена в shop.txt.\n"
                                                     : "Не удалось записать shop.txt.\n");
            break;
        default:
            cout << "Такой операции нет. Введите ? для списка команд.\n";
    }
}
} // namespace

int main() {
    configureTerminal();
    try {
        StoreLock lock;
        Store store = loadStore();
        ensureStarterCatalog(store);
        const bool interactive = hasInteractiveMenu();
        bool welcome = interactive;
        if (!interactive) {
            showTextMenu();
            if (store.categories.empty()) {
                cout << "\nКаталог пока пуст. Начните с 1 — создать категорию.\n";
            }
        }
        for (;;) {
            try {
                Id choice;
                if (welcome) {
                    welcome = false;
                    choice = 10;
                } else if (interactive) {
                    choice = chooseAction(store.categories.empty());
                } else {
                    const string command = readText("\nEnter — продажа · ? — меню · номер действия > ", true);
                    if (command == "?") {
                        showTextMenu(true);
                        continue;
                    }
                    choice = command.empty() ? 10 : parseNumber(command);
                }
                if (choice == 0) {
                    return 0;
                }
                runCommand(store, choice);
            } catch (const BackToMenu&) {
                if (!interactive) showTextMenu();
                continue;
            } catch (const exception& error) {
                // Ошибка одной команды позволяет вернуться к выбору действия.
                cerr << "Ошибка: " << error.what() << '\n';
            }
            if (interactive) {
                cout << "\nНажмите Enter, чтобы вернуться в меню." << flush;
                readLine();
            }
        }
    // Сюда попадаем и при окончании ввода во время покупки: незавершённая корзина была только в памяти.
    } catch (const EndOfInput&) {
        return 0;
    } catch (const exception& error) {
        cerr << "Ошибка запуска: " << error.what() << '\n';
        return 1;
    }
}
