#include "menu.hpp"
#include "terminal.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <array>
#include <iterator>

namespace {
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
constexpr array<Action, 15> actions = {{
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
}};

constexpr Action allActions = {"Все операции", "Каталог, клиенты, склад и отчёты"};

int menuSize(bool expanded) {
    return expanded ? static_cast<int>(actions.size()) - 1 : static_cast<int>(std::size(home));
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
} // namespace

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
            } else if (action < static_cast<int>(actions.size())) {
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
