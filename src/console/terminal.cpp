#include "../shop.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#include <termios.h>
#endif

using namespace std;

enum Key { up = -10, down, leftKey, rightKey, back, quit, unknownKey };
struct ScreenSize { int columns, rows; };

class MenuScreen {
public:
    MenuScreen();
    ~MenuScreen();
    MenuScreen(const MenuScreen&) = delete;
    MenuScreen& operator=(const MenuScreen&) = delete;
    bool active = false;
private:
#ifndef _WIN32
    termios original_{};
#endif
};

static bool enableTerminal() {
#ifdef _WIN32
    DWORD input, output;
    HANDLE screen = GetStdHandle(STD_OUTPUT_HANDLE);
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &input) &&
           GetConsoleMode(screen, &output) &&
           SetConsoleMode(screen, output | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
#else
    const char* term = getenv("TERM");
    termios mode{};
    return term && string(term) != "dumb" && tcgetattr(fileno(stdin), &mode) == 0 &&
           tcgetattr(fileno(stdout), &mode) == 0;
#endif
}

MenuScreen::MenuScreen() {
#ifndef _WIN32
    if (tcgetattr(fileno(stdin), &original_) != 0) return;
    termios mode = original_;
    mode.c_lflag &= ~(ICANON | ECHO | ISIG);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(fileno(stdin), TCSANOW, &mode) != 0) return;
#endif
    active = true;
    cout << "\033[?1049h\033[?25l";
}

MenuScreen::~MenuScreen() {
    if (!active) return;
    cout << "\033[0m\033[?25h\033[?1049l" << flush;
#ifndef _WIN32
    tcsetattr(fileno(stdin), TCSANOW, &original_);
#endif
}

static int readKey() {
#ifdef _WIN32
    INPUT_RECORD event;
    DWORD count;
    while (ReadConsoleInputW(GetStdHandle(STD_INPUT_HANDLE), &event, 1, &count) && count) {
        if (event.EventType != KEY_EVENT || !event.Event.KeyEvent.bKeyDown) continue;
        const auto& key = event.Event.KeyEvent;
        if (key.wVirtualKeyCode == VK_UP) return up;
        if (key.wVirtualKeyCode == VK_DOWN) return down;
        if (key.wVirtualKeyCode == VK_LEFT) return leftKey;
        if (key.wVirtualKeyCode == VK_RIGHT) return rightKey;
        if (key.wVirtualKeyCode == VK_ESCAPE) return back;
        return key.uChar.UnicodeChar;
    }
    return quit;
#else
    int ch = getchar();
    if (ch == EOF) return quit;
    if (ch != 27) return ch;

    // Стрелка начинается с Esc. Даём терминалу 0,1 секунды на продолжение.
    const int keyboard = fileno(stdin);
    termios normal{};
    if (tcgetattr(keyboard, &normal) != 0) return quit;
    termios timed = normal;
    timed.c_cc[VMIN] = 0;
    timed.c_cc[VTIME] = 1;
    if (tcsetattr(keyboard, TCSANOW, &timed) != 0) return quit;
    const int prefix = getchar();
    if (prefix == '[' || prefix == 'O') ch = getchar();
    clearerr(stdin); // Истечение таймера у getchar выглядит как конец ввода.
    if (tcsetattr(keyboard, TCSANOW, &normal) != 0) return quit;
    if (prefix == EOF) return back;
    if (prefix != '[' && prefix != 'O') return unknownKey;
    if (ch == 'A') return up;
    if (ch == 'B') return down;
    if (ch == 'C') return rightKey;
    if (ch == 'D') return leftKey;
    return unknownKey;
#endif
}

static bool isEnterKey(int key) {
    return key == '\r' || key == '\n';
}

static bool isExitKey(int key) {
    // Конец ввода, Ctrl+C, Ctrl+D или Ctrl+Z в режиме чтения клавиш.
    return key == quit || key == 3 || key == 4 || key == 26;
}

bool hasInteractiveMenu() {
    static const bool enabled = enableTerminal();
    return enabled;
}

static ScreenSize screenSize() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        return {info.srWindow.Right - info.srWindow.Left + 1,
                info.srWindow.Bottom - info.srWindow.Top + 1};
    }
#else
    // stty выводит сначала число строк, затем число столбцов.
    if (FILE* output = popen("stty size 2>/dev/null", "r")) {
        ScreenSize size{};
        const int fields = fscanf(output, "%d%d", &size.rows, &size.columns);
        const int status = pclose(output);
        if (status == 0 && fields == 2 && size.rows > 0 && size.columns > 0) return size;
    }
#endif
    return {80, 25};
}

void configureTerminal() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
}

static void clearScreen() {
    cout << "\033[H\033[2J";
}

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
        if (line.front() == L'\x1a') {
            throw EndOfInput{};
        }
        line.pop_back();
        if (line.empty()) {
            return {};
        }
        const int length = static_cast<int>(line.size());
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.data(), length, nullptr, 0, nullptr, nullptr);
        string text(bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.data(), length, text.data(), bytes, nullptr, nullptr);
        return text;
    }
#endif
    string input;
    if (!getline(cin, input)) {
        throw EndOfInput{};
    }
    return input;
}

// Главное меню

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

static int menuSize(bool expanded) {
    return expanded ? actionCount - 1 : shortcutCount;
}

static int actionNumber(bool expanded, int index) {
    return expanded ? index + 1 : home[index].number;
}

static const Action& actionFor(int number) {
    return number == more ? allActions : actions[number];
}

static bool useColor() {
    static const bool enabled = hasInteractiveMenu() && !getenv("NO_COLOR");
    return enabled;
}

static const char* highlight() { return useColor() ? "\033[1;36m" : ""; }
static const char* endHighlight() { return useColor() ? "\033[0m" : ""; }

string highlighted(const string& text) {
    return highlight() + text + endHighlight();
}

static int windowStart(int selected, int count, int rows) {
    return clamp(selected - rows / 2, 0, max(0, count - rows));
}

static void moveSelection(int& selected, int key, int count) {
    if (count) selected = (selected + count + (key == down ? 1 : -1)) % count;
}

static void draw(int selected, bool expanded, bool emptyCatalog,
          const string& digits, const string& message) {
    clearScreen();
    cout << "\n  " << highlight() << "GUCCI" << endHighlight()
         << "   /   " << (expanded ? "Все операции" : "Касса") << "\n"
         << "  ────────────────────────────────────────\n\n";
    const int size = menuSize(expanded);
    const int start = windowStart(selected, size, 7);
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
            moveSelection(selected, key, size);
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

void showTextMenu(bool expanded) {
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
// Выравниваем русские подписи по символам UTF-8. Управляющие знаки из базы
// не должны перемещать курсор или разрывать строку экранной таблицы.
static string cell(const string& value, int width) {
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

static int pick(const string& title, const vector<string>& labels, int selected = 0) {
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

static string itemName(const CatalogEntry& e) { return e.model + " · " + e.color + " · " + e.size; }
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
        auto row = lines.begin();
        while (row != lines.end() && row->productIndex < productIndex) ++row;
        const bool present = row != lines.end() && row->productIndex == productIndex;
        if (add) {
            if ((present ? row->quantity : 0) >= item.stock) return "Достигнут остаток на складе.";
            if (item.price > numeric_limits<Money>::max() - total) return "Сумма превышает допустимую.";
            if (present) ++row->quantity;
            else lines.insert(row, {productIndex, 1});
            total += item.price;
        } else if (present) {
            total -= item.price;
            if (--row->quantity == 0) lines.erase(row);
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

static string productRow(const vector<CatalogEntry>& products, int index, const Selection& sel) {
    if (index >= static_cast<int>(products.size())) return {};
    const string marker = index == sel.product && sel.focus == Focus::catalog ? "▸ " : "  ";
    return marker + itemName(products[index]);
}

static string basketRow(const vector<CatalogEntry>& products, const Basket& basket, int index,
                 const Selection& sel) {
    if (basket.lines.empty() && index == 0) return "Корзина пуста";
    if (index >= static_cast<int>(basket.lines.size())) return {};

    const BasketLine& line = basket.lines[index];
    const CatalogEntry& item = products[line.productIndex];
    const string marker = index == sel.line && sel.focus == Focus::cart ? "▸ " : "  ";
    return marker + to_string(line.quantity) + " × " + formatMoney(item.price) + "  " + itemName(item);
}

static void drawSale(const Customer& buyer, const vector<CatalogEntry>& products, const Basket& basket,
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

static vector<string> customerNames(const vector<Customer>& customers) {
    vector<string> names;
    for (const Customer& customer : customers) names.push_back(customer.name + " · " + customer.email);
    return names;
}

int chooseSaleCustomer(const vector<Customer>& customers) {
    MenuScreen screen;
    if (!screen.active) return -1;
    auto names = customerNames(customers);
    names.insert(names.begin(), "Зарегистрировать нового покупателя");
    return pick("GUCCI  /  Покупатель", names);
}

Sale prepareRegisterSale(const vector<Customer>& customers,
                         const vector<CatalogEntry>& catalog, int buyer) {
    MenuScreen screen;
    if (!screen.active) return {};
    const auto names = customerNames(customers);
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
