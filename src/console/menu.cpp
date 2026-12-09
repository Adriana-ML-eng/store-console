#include "menu.hpp"
#include "terminal.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
using namespace std;

struct Action {
    int number;
    const char* label;
    const char* hint;
};

constexpr int more = -1;
const vector<Action> home = {
    {10, "Новая продажа", "Выбрать покупателя и собрать корзину"},
    {12, "Чеки покупок", "Найти покупку и открыть её чек"},
    {4, "Каталог", "Посмотреть товары, цены и остатки"},
    {more, "Все операции", "Каталог, клиенты, склад и отчёты"},
    {0, "Выход", "Закрыть магазин"},
};
const vector<Action> operations = {
    {1, "Добавить категорию", "Каталог"}, {2, "Добавить модель", "Каталог"},
    {3, "Добавить вариант", "Каталог"}, {4, "Посмотреть каталог", "Каталог"},
    {5, "Зарегистрировать покупателя", "Покупатели"}, {6, "Список покупателей", "Покупатели"},
    {7, "Принять товар", "Склад"}, {8, "Списать товар", "Склад"},
    {9, "Проверить остаток", "Склад"}, {10, "Новая продажа", "Касса"},
    {11, "История покупателя", "Касса"}, {12, "Чеки покупок", "Касса"},
    {13, "Журнал движений", "Склад"}, {14, "Выгрузить shop.txt", "Отчёты"},
};

bool useColor() {
    static const bool enabled = hasInteractiveMenu() && !getenv("NO_COLOR");
    return enabled;
}

void draw(const vector<Action>& items, int selected, bool expanded, bool emptyCatalog,
          const string& digits, const string& message) {
    cout << "\033[H\033[2J\n  " << highlight() << "МАГАЗИН" << endHighlight()
         << "   /   " << (expanded ? "Все операции" : "Касса") << "\n"
         << "  ────────────────────────────────────────\n\n";
    const int size = static_cast<int>(items.size());
    const int start = clamp(selected - 3, 0, max(0, size - 7));
    for (int i = start; i < min(size, start + 7); ++i) {
        const bool current = i == selected;
        cout << "  ";
        if (current && useColor()) cout << "\033[30;106m";
        cout << (current ? " ▸ " : "   ");
        if (expanded) cout << items[i].number << "  ";
        cout << items[i].label << (current ? "  " : "") << (current ? endHighlight() : "") << '\n';
    }
    cout << "\n  " << items[selected].hint;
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
        const auto& items = expanded ? operations : home;
        draw(items, selected, expanded, emptyCatalog, digits, message);
        const int key = readKey();
        const int size = static_cast<int>(items.size());
        message.clear();
        if (key == quit || key == 3 || key == 4 || key == 26) return 0;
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
        } else if (key == '\r' || key == '\n') {
            const int action = digits.empty() ? items[selected].number : std::stoi(digits);
            digits.clear();
            if (action == more) {
                expanded = true;
                selected = 0;
            } else if (action <= 14) {
                return action;
            } else {
                message = "Введите номер от 0 до 14.";
            }
        }
    }
}
