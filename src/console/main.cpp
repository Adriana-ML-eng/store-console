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

namespace {
struct EndOfInput {};

std::string readText(const char* prompt) {
    std::cout << prompt;
    std::string input;
    if (!std::getline(std::cin, input)) {
        throw EndOfInput{};
    }
    const auto first = input.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        throw std::invalid_argument("Введите значение.");
    }
    return input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
}

std::int64_t parseNumber(std::string_view input) {
    if (input.empty() || input.front() == '-') {
        throw std::invalid_argument("Введите целое неотрицательное число.");
    }
    std::int64_t value = 0;
    const auto result = std::from_chars(input.data(), input.data() + input.size(), value);
    if (result.ec != std::errc{} || result.ptr != input.data() + input.size()) {
        throw std::invalid_argument("Введите целое неотрицательное число.");
    }
    return value;
}

std::int64_t readNumber(const char* prompt) {
    return parseNumber(readText(prompt));
}

Money readPrice() {
    const std::string input = readText("Цена в рублях (например, 350,50): ");
    const auto separator = input.find_first_of(",.");
    const Money rubles = parseNumber(std::string_view(input).substr(0, separator));
    Money kopecks = 0;
    if (separator != std::string::npos) {
        const auto fraction = std::string_view(input).substr(separator + 1);
        if (fraction.empty() || fraction.size() > 2) {
            throw std::invalid_argument("Укажите одну или две цифры после разделителя.");
        }
        kopecks = parseNumber(fraction) * (fraction.size() == 1 ? 10 : 1);
    }
    if (rubles > (std::numeric_limits<Money>::max() - kopecks) / 100) {
        throw std::overflow_error("Цена слишком велика.");
    }
    return rubles * 100 + kopecks;
}

void showCatalog(sqlite3* db) {
    std::cout << "Категории:\n";
    for (const Category& category : getCategories(db)) {
        std::cout << "№" << category.id << " · " << category.name << '\n';
    }
    const Id categoryId = readNumber("Номер категории (0 — все): ");
    const auto catalog = getProductsByCategory(db, categoryId);
    if (catalog.empty()) {
        std::cout << "Товаров в этой выборке нет.\n";
    }
    for (const CatalogEntry& entry : catalog) {
        std::cout << "Модель №" << entry.productId << " · " << entry.category << " · " << entry.model;
        if (entry.variantId == 0) {
            std::cout << " · без вариантов\n";
        } else {
            std::cout << " · вариант №" << entry.variantId << " · " << entry.color << " · " << entry.size
                      << " · " << formatMoney(entry.price) << " · остаток " << entry.stock << " шт.\n";
        }
    }
}

void showCustomers(sqlite3* db) {
    const auto customers = getCustomers(db);
    if (customers.empty()) {
        std::cout << "Покупателей пока нет.\n";
    }
    for (const Customer& customer : customers) {
        std::cout << "№" << customer.id << " · " << customer.name << " · " << customer.email << '\n';
    }
}

void showMovements(sqlite3* db) {
    const auto movements = getStockMovements(db, readNumber("Номер варианта (0 — все): "));
    if (movements.empty()) {
        std::cout << "Движений товара пока нет.\n";
    }
    for (const StockMovement& movement : movements) {
        const char* kind = movement.kind == "receipt" ? "Приход" :
                           movement.kind == "write_off" ? "Списание" : "Продажа";
        std::cout << movement.date << " · вариант №" << movement.variantId << " · " << kind
                  << " (" << std::showpos << movement.delta << std::noshowpos << " шт.) · "
                  << movement.before << " → " << movement.after;
        if (movement.orderId != 0) {
            std::cout << " · покупка №" << movement.orderId;
        }
        std::cout << '\n';
    }
}

void showAndSaveReceipt(sqlite3* db, Id orderId) {
    writeReceipt(std::cout, db, orderId);
    const auto path = std::filesystem::path("receipts") / ("receipt_" + std::to_string(orderId) + ".txt");
    if (saveReceipt(db, orderId, path)) {
        std::cout << "Чек сохранён в " << path.generic_string() << '\n';
    } else {
        std::cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

void checkout(sqlite3* db) {
    const Id customerId = readNumber("Номер покупателя: ");
    std::vector<CartItem> cart;
    for (;;) {
        const Id variantId = readNumber("Номер варианта (0 — оформить корзину): ");
        if (variantId == 0) {
            break;
        }
        cart.push_back({variantId, readNumber("Количество: ")});
    }

    const Id orderId = createOrder(db, customerId, cart);
    std::cout << "Покупка №" << orderId << " оформлена.\n";
    showAndSaveReceipt(db, orderId);
}

void showHistory(sqlite3* db) {
    const auto orders = getCustomerOrders(db, readNumber("Номер покупателя: "));
    if (orders.empty()) {
        std::cout << "Покупок пока нет.\n";
    }
    for (Id id : orders) {
        const Order order = getOrder(db, id);
        std::cout << "Покупка №" << id << " · " << order.date << " · " << formatMoney(orderTotal(order)) << '\n';
    }
}

void showMenu() {
    std::cout << R"(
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

void runCommand(sqlite3* db, std::int64_t choice) {
    switch (choice) {
        case 1: {
            const Id id = addCategory(db, readText("Название категории: "));
            std::cout << "Категория №" << id << " добавлена.\n";
            break;
        }
        case 2: {
            const Id categoryId = readNumber("Номер категории: ");
            const Id id = addProduct(db, categoryId, readText("Название модели: "));
            std::cout << "Модель №" << id << " добавлена.\n";
            break;
        }
        case 3: {
            const Id productId = readNumber("Номер модели: ");
            const std::string color = readText("Цвет: ");
            const std::string size = readText("Размер: ");
            const Id id = addVariant(db, productId, color, size, readPrice());
            std::cout << "Вариант №" << id << " добавлен.\n";
            break;
        }
        case 4:
            showCatalog(db);
            break;
        case 5: {
            const std::string name = readText("Имя: ");
            const Id id = addCustomer(db, name, readText("Электронная почта: "));
            std::cout << "Покупатель №" << id << " зарегистрирован.\n";
            break;
        }
        case 6:
            showCustomers(db);
            break;
        case 7:
        case 8: {
            const Id variantId = readNumber("Номер варианта: ");
            const Quantity quantity = readNumber("Количество: ");
            const bool saved = choice == 7 ? receiveStock(db, variantId, quantity) :
                                            writeOffStock(db, variantId, quantity);
            if (saved) {
                std::cout << "Движение записано. Остаток: " << getStock(db, variantId) << " шт.\n";
            } else {
                std::cout << "Недостаточно товара для списания.\n";
            }
            break;
        }
        case 9: {
            const Quantity stock = getStock(db, readNumber("Номер варианта: "));
            std::cout << "Остаток: " << stock << " шт.\n";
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
            std::cout << (exportShop(db, "shop.txt") ? "Выгрузка сохранена в shop.txt.\n"
                                                     : "Не удалось записать shop.txt.\n");
            break;
        default:
            std::cout << "Выберите пункт меню.\n";
    }
}
} // namespace

int main() {
    try {
        const std::unique_ptr<sqlite3, decltype(&closeDatabase)> db(openDatabase("shop.db"), closeDatabase);
        for (;;) {
            showMenu();
            try {
                const auto choice = readNumber("Действие: ");
                if (choice == 0) {
                    return 0;
                }
                runCommand(db.get(), choice);
            } catch (const std::exception& error) {
                std::cerr << "Ошибка: " << error.what() << '\n';
            }
        }
    } catch (const EndOfInput&) {
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка запуска: " << error.what() << '\n';
        return 1;
    }
}
