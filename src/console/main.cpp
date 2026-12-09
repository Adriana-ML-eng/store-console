#include "../catalog/catalog.hpp"
#include "../customers/customers.hpp"
#include "../database/database.hpp"
#include "../orders/orders.hpp"
#include "../reports/reports.hpp"
#include "../stock/stock.hpp"

#include <charconv>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string_view>

using namespace std;

namespace {
// Окончание ввода завершает весь сеанс, в том числе при незаполненной корзине.
struct EndOfInput {};

// getline читает всю строку, поэтому имя «Анна Иванова» остаётся одним ответом.
string readText(const char* prompt) {
    cout << prompt;
    string input;
    if (!getline(cin, input)) {
        throw EndOfInput{};
    }
    // Убираем пробелы только по краям: имя покупателя или модели может состоять из нескольких слов.
    const auto first = input.find_first_not_of(" \t\r");
    // npos означает, что поиск дошёл до конца строки. Такой ответ состоял только из пробелов.
    if (first == string::npos) {
        throw invalid_argument("Введите значение.");
    }
    return input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
}

int64_t parseNumber(string_view input) {
    if (input.empty() || input.front() == '-') {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    int64_t value = 0;
    // Проверяем также конец строки, чтобы ввод вроде «10шт» не превратился в число 10.
    const auto result = from_chars(input.data(), input.data() + input.size(), value);
    if (result.ec != errc{} || result.ptr != input.data() + input.size()) {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    return value;
}

int64_t readNumber(const char* prompt) {
    return parseNumber(readText(prompt));
}

Money readPrice() {
    const string input = readText("Цена в рублях (например, 350,50): ");
    const auto separator = input.find_first_of(",.");
    const Money rubles = parseNumber(string_view(input).substr(0, separator));
    // Разбираем дробную часть как целое число: 350,5 и 350,50 дают одинаковую цену.
    Money kopecks = 0;
    if (separator != string::npos) {
        const auto fraction = string_view(input).substr(separator + 1);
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

void showCatalog(sqlite3* db) {
    cout << "Категории:\n";
    for (const Category& category : getCategories(db)) {
        cout << "№" << category.id << " · " << category.name << '\n';
    }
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

void showMovements(sqlite3* db) {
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
    if (saveReceipt(db, orderId, path, &cout)) {
        cout << "Чек сохранён в " << path.generic_string() << '\n';
    } else {
        cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

void checkout(sqlite3* db) {
    const Id customerId = readNumber("Номер покупателя: ");
    // Корзина живёт в памяти до завершения ввода. Ноль вместо номера варианта подтверждает её.
    vector<CartItem> cart;
    for (;;) {
        const Id variantId = readNumber("Номер варианта (0 — оформить корзину): ");
        if (variantId == 0) {
            break;
        }
        // Одна пара значений образует CartItem. Повторный выбор того же варианта обработает модуль заказов.
        cart.push_back({variantId, readNumber("Количество: ")});
    }

    // Успешный возврат ID означает, что заказ уже сохранён. Теперь по этому ID можно сформировать чек.
    const Id orderId = createOrder(db, customerId, cart);
    cout << "Покупка №" << orderId << " оформлена.\n";
    showAndSaveReceipt(db, orderId);
}

// Сначала находим покупки одного клиента, затем выводим дату и сумму каждой.
void showHistory(sqlite3* db) {
    const auto orders = getCustomerOrders(db, readNumber("Номер покупателя: "));
    if (orders.empty()) {
        cout << "Покупок пока нет.\n";
    }
    for (Id id : orders) {
        const Order order = getOrder(db, id);
        cout << "Покупка №" << id << " · " << order.date << " · " << formatMoney(orderTotal(order)) << '\n';
    }
}

void showMenu() {
    cout << R"(
1. Добавить категорию
2. Добавить модель
3. Добавить вариант
4. Показать каталог
5. Зарегистрировать покупателя
6. Показать покупателей
7. Приход товара
8. Списание товара
9. Показать остаток варианта
10. Оформить покупку
11. Показать историю покупателя
12. Показать и сохранить чек
13. Показать журнал склада
14. Выгрузить данные в shop.txt
0. Выход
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
            const Id categoryId = readNumber("Номер категории: ");
            const Id id = addProduct(db, categoryId, readText("Название модели: "));
            cout << "Модель №" << id << " добавлена.\n";
            break;
        }
        case 3: {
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
        case 5: {
            const string name = readText("Имя: ");
            const Id id = addCustomer(db, name, readText("Электронная почта: "));
            cout << "Покупатель №" << id << " зарегистрирован.\n";
            break;
        }
        case 6:
            showCustomers(db);
            break;
        // У прихода и списания одинаковые вопросы. Номер команды определяет, прибавить количество или вычесть.
        case 7:
        case 8: {
            const Id variantId = readNumber("Номер варианта: ");
            const Quantity quantity = readNumber("Количество: ");
            const bool saved = choice == 7 ? receiveStock(db, variantId, quantity) :
                                            writeOffStock(db, variantId, quantity);
            if (saved) {
                cout << "Движение записано. Остаток: " << getStock(db, variantId) << " шт.\n";
            } else {
                cout << "Недостаточно товара для списания.\n";
            }
            break;
        }
        case 9: {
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
        case 12:
            showAndSaveReceipt(db, readNumber("Номер покупки: "));
            break;
        case 13:
            showMovements(db);
            break;
        case 14:
            cout << (exportShop(db, "shop.txt") ? "Выгрузка сохранена в shop.txt.\n"
                                                     : "Не удалось записать shop.txt.\n");
            break;
        default:
            cout << "Выберите пункт меню.\n";
    }
}
} // namespace

int main() {
    try {
        // Одно подключение обслуживает все команды и закрывается при любом выходе из main.
        const unique_ptr<sqlite3, decltype(&closeDatabase)> db(openDatabase("shop.db"), closeDatabase);
        for (;;) {
            showMenu();
            try {
                const auto choice = readNumber("Действие: ");
                if (choice == 0) {
                    return 0;
                }
                // get() передаёт указатель на открытое соединение. Владельцем соединения остаётся main.
                runCommand(db.get(), choice);
            } catch (const exception& error) {
                // Ошибка одной команды позволяет вернуться к выбору действия.
                cerr << "Ошибка: " << error.what() << '\n';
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
