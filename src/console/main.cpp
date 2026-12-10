#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"
#include "../reports/reports.hpp"
#include "../stock/stock.hpp"

#include "input.hpp"
#include "menu.hpp"
#include "register.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace std;

namespace {
// Окончание ввода завершает весь сеанс, в том числе при незаполненной корзине.
struct EndOfInput {};
struct BackToMenu {};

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

int64_t readNumber(const char* prompt) {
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

void showCategories(sqlite3* db) {
    cout << "Категории:\n";
    for (const Category& category : getCategories(db)) {
        cout << "№" << category.id << " · " << category.name << '\n';
    }
}

void showCatalog(sqlite3* db) {
    showCategories(db);
    // Номер здесь выбирает фильтр списка. Для покупки дальше понадобится номер варианта из этого списка.
    const Id categoryId = readNumber("Номер категории (0 — все): ");
    const auto catalog = getProductsByCategory(db, categoryId);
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
void showCustomers(sqlite3* db) {
    const auto customers = getCustomers(db);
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

void showMovements(sqlite3* db) {
    showVariants(getProductsByCategory(db));
    const auto movements = getStockMovements(db, readNumber("Номер варианта (0 — все): "));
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
void showAndSaveReceipt(sqlite3* db, Id orderId) {
    const auto path = filesystem::path("receipts") / ("receipt_" + to_string(orderId) + ".txt");
    ostringstream preview;
    const bool saved = saveReceipt(db, orderId, path, &preview);
    const string receipt = preview.str();
    const auto total = receipt.rfind("\nИтого:");
    if (total == string::npos) {
        cout << receipt;
    } else {
        cout << receipt.substr(0, total + 1) << highlight() << receipt.substr(total + 1) << endHighlight();
    }
    if (saved) {
        cout << "Чек сохранён в " << path.generic_string() << '\n';
    } else {
        cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

Customer registerCustomer(sqlite3* db) {
    cout << "\nGUCCI  /  Регистрация покупателя\n"
         << "Введите имя и почту для карточки покупателя. / — в главное меню.\n";
    const string name = readText("Имя: ");
    for (;;) {
        const string email = readText("Электронная почта: ");
        try {
            const Id id = addCustomer(db, name, email);
            cout << "Покупатель №" << id << " зарегистрирован.\n";
            return {id, name, email};
        } catch (const domain_error& error) {
            cout << error.what() << '\n';
        }
    }
}

void checkout(sqlite3* db) {
    auto customers = getCustomers(db);
    const auto catalog = getProductsByCategory(db);
    if (none_of(catalog.begin(), catalog.end(), [](const CatalogEntry& e) { return e.stock > 0; })) {
        cout << "На складе нет товаров для продажи. Добавьте товар через каталог (?), затем оформите приход (7).\n";
        return;
    }

    if (hasInteractiveMenu()) {
        const auto selected = customers.empty() ? optional<int>(0) : chooseSaleCustomer(customers);
        if (!selected) throw BackToMenu{};
        int buyer = *selected - 1;
        if (*selected == 0) {
            buyer = static_cast<int>(customers.size());
            customers.push_back(registerCustomer(db));
        }
        const auto orderId = registerSale(db, customers, catalog, buyer);
        if (!orderId) throw BackToMenu{};
        cout << "\nПокупка №" << *orderId << " оформлена.\n";
        showAndSaveReceipt(db, *orderId);
        return;
    }
    Id customerId;
    if (customers.empty()) {
        customerId = registerCustomer(db).id;
    } else {
        cout << "1. Выберите покупателя\n";
        for (const auto& customer : customers) {
            cout << "   " << customer.id << "  " << customer.name << " · " << customer.email << '\n';
        }
        for (;;) {
            customerId = readNumber("Номер покупателя > ");
            const auto buyer = find_if(customers.begin(), customers.end(),
                                       [customerId](const Customer& c) { return c.id == customerId; });
            if (buyer != customers.end()) {
                cout << "\n2. Соберите корзину. Покупатель: " << buyer->name << '\n';
                break;
            }
            cout << "Выберите номер покупателя из списка или введите / для отмены.\n";
        }
    }

    showVariants(catalog);

    vector<CartItem> cart;
    Money total = 0;
    for (;;) {
        const Id id = readNumber(cart.empty() ? "Номер товара > " :
                                 "Следующий товар или 0 — подтвердить покупку > ");
        if (id == 0) {
            if (cart.empty()) {
                cout << "Корзина пуста. Продажа отменена.\n";
                return;
            }
            break;
        }
        const auto item = find_if(catalog.begin(), catalog.end(),
                                  [id](const CatalogEntry& e) { return e.variantId == id; });
        if (item == catalog.end()) {
            cout << "Такого номера в списке нет. Выберите товар ещё раз.\n";
            continue;
        }
        cout << item->model << " · " << item->color << " · размер " << item->size << '\n';
        const Quantity quantity = readNumber("Количество, шт. > ");
        if (quantity == 0) {
            cout << "Количество должно быть больше нуля. Выберите товар ещё раз.\n";
            continue;
        }
        if (quantity > (numeric_limits<Money>::max() - total) / item->price) {
            cout << "Сумма слишком велика. Выберите меньшее количество.\n";
            continue;
        }
        cart.push_back({id, quantity});
        total += quantity * item->price;
        cout << "Добавлено: " << item->model << " × " << quantity << ". В корзине на "
             << highlight() << formatMoney(total) << endHighlight() << ".\n";
    }

    const Id orderId = createOrder(db, customerId, cart);
    cout << "\nПокупка №" << orderId << " оформлена.\n";
    showAndSaveReceipt(db, orderId);
}

// Сначала находим покупки одного клиента, затем выводим дату и сумму каждой.
void showHistory(sqlite3* db) {
    showCustomers(db);
    const auto orders = getCustomerOrders(db, readNumber("Номер покупателя: "));
    if (orders.empty()) {
        cout << "Покупок пока нет.\n";
    }
    for (const OrderSummary& order : orders) {
        cout << "Покупка №" << order.id << " · " << order.date << " · " << formatMoney(order.total) << '\n';
    }
}

void showMenu() {
    cout << R"(
МАГАЗИН  /  КАССА
────────────────────────────────────────────────
  Enter   Новая продажа
     12   Открыть чек покупки
      4   Посмотреть каталог

      ?   Все операции магазина
      0   Выход
)";
}

void showAllActions() {
    cout << R"(
ВСЕ ОПЕРАЦИИ
────────────────────────────────────────────────
Продажи       10  Новая продажа     11  История покупателя
              12  Открыть чек

Каталог        4  Посмотреть         1  Добавить категорию
               2  Добавить модель    3  Добавить вариант

Покупатели     5  Зарегистрировать   6  Показать список

Склад          7  Принять товар      8  Списать товар
               9  Узнать остаток    13  Журнал движений

Отчёты        14  Выгрузить данные в shop.txt

Введите номер операции. Внутри операции / вернёт в меню.
)";
}

// Меню собирает параметры, а проверки и запись данных выполняет соответствующий модуль.
void runCommand(sqlite3* db, int64_t choice) {
    switch (choice) {
        case 1: {
            const Id id = addCategory(db, readText("Название категории: "));
            cout << "Категория №" << id << " добавлена.\n";
            break;
        }
        case 2: {
            showCategories(db);
            const Id categoryId = readNumber("Номер категории: ");
            const Id id = addProduct(db, categoryId, readText("Название модели: "));
            cout << "Модель №" << id << " добавлена.\n";
            break;
        }
        case 3: {
            Id previous = 0;
            for (const auto& entry : getProductsByCategory(db)) {
                if (entry.productId != previous) {
                    cout << "   " << entry.productId << "  " << entry.model << " · " << entry.category << '\n';
                    previous = entry.productId;
                }
            }
            const Id productId = readNumber("Номер модели: ");
            const string color = readText("Цвет: ");
            const string size = readText("Размер: ");
            const Id id = addVariant(db, productId, color, size, readPrice());
            cout << "Вариант №" << id << " добавлен.\n";
            break;
        }
        case 4:
            showCatalog(db);
            break;
        case 5:
            registerCustomer(db);
            break;
        case 6:
            showCustomers(db);
            break;
        // У прихода и списания одинаковые вопросы. Номер команды определяет, прибавить количество или вычесть.
        case 7:
        case 8: {
            showVariants(getProductsByCategory(db));
            const Id variantId = readNumber("Номер варианта: ");
            const Quantity quantity = readNumber("Количество: ");
            if (choice == 7) {
                receiveStock(db, variantId, quantity);
            } else if (!writeOffStock(db, variantId, quantity)) {
                cout << "Недостаточно товара для списания.\n";
                break;
            }
            cout << "Движение записано. Остаток: " << getStock(db, variantId) << " шт.\n";
            break;
        }
        case 9: {
            showVariants(getProductsByCategory(db));
            const Quantity stock = getStock(db, readNumber("Номер варианта: "));
            cout << "Остаток: " << stock << " шт.\n";
            break;
        }
        case 10:
            checkout(db);
            break;
        case 11:
            showHistory(db);
            break;
        case 12: {
            const auto recent = getRecentReceipts(db, hasInteractiveMenu() ? -1 : 8);
            if (recent.empty()) {
                cout << "Чеков пока нет. Чтобы оформить первую продажу, введите 10.\n";
                break;
            }
            if (hasInteractiveMenu()) {
                const auto id = chooseReceipt(recent);
                if (!id) throw BackToMenu{};
                showAndSaveReceipt(db, *id);
                break;
            }
            cout << "\nПОСЛЕДНИЕ ЧЕКИ\n";
            for (const auto& receipt : recent) {
                cout << "   " << receipt.id << "  " << receipt.customer << " · " << receipt.date
                     << " · " << formatMoney(receipt.total) << '\n';
            }
            showAndSaveReceipt(db, readNumber("Номер чека (можно ввести и более ранний) > "));
            break;
        }
        case 13:
            showMovements(db);
            break;
        case 14:
            cout << (exportShop(db, "shop.txt") ? "Выгрузка сохранена в shop.txt.\n"
                                                     : "Не удалось записать shop.txt.\n");
            break;
        default:
            cout << "Такой операции нет. Введите ? для списка команд.\n";
    }
}
} // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    try {
        // Одно подключение обслуживает все команды и закрывается при любом выходе из main.
        const unique_ptr<sqlite3, decltype(&closeDatabase)> db(openDatabase("shop.db"), closeDatabase);
        ensureStarterCatalog(db.get());
        const bool interactive = hasInteractiveMenu();
        bool welcome = interactive;
        if (!interactive) {
            showMenu();
            if (getCategories(db.get()).empty()) {
                cout << "\nКаталог пока пуст. Начните с 1 — создать категорию.\n";
            }
        }
        for (;;) {
            try {
                int64_t choice;
                if (welcome) {
                    welcome = false;
                    choice = 10;
                } else if (interactive) {
                    choice = chooseAction(getCategories(db.get()).empty());
                } else {
                    const string command = readText("\nEnter — продажа · ? — меню · номер действия > ", true);
                    if (command == "?") {
                        showAllActions();
                        continue;
                    }
                    choice = command.empty() ? 10 : parseNumber(command);
                }
                if (choice == 0) {
                    return 0;
                }
                // get() передаёт указатель на открытое соединение. Владельцем соединения остаётся main.
                runCommand(db.get(), choice);
            } catch (const BackToMenu&) {
                if (!interactive) showMenu();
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
