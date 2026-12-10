#include "../shop.hpp"

#include <iostream>

using namespace std;

namespace {
// Ввод чисел и цен
Id parseNumber(const string& input) {
    if (!input.empty() && input.find_first_not_of("0123456789") == string::npos) {
        try {
            return stoll(input);
        } catch (const out_of_range&) {
            // Слишком длинное число обрабатываем так же, как неверный ввод.
        }
    }
    throw invalid_argument("Введите целое неотрицательное число.");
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
        cout << receipt.substr(0, total + 1) << highlighted(receipt.substr(total + 1));
    }
    if (saved) {
        cout << "Чек сохранён в " << path << '\n';
    } else {
        cout << "Не удалось записать чек. Его можно сохранить повторно через пункт 12.\n";
    }
}

Id registerCustomer(Store& store) {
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
            return id;
        } catch (const domain_error& error) {
            cout << error.what() << '\n';
        }
    }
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

Sale prepareTextSale(Store& store, const vector<CatalogEntry>& catalog) {
    Id customerId;
    if (store.customers.empty()) {
        customerId = registerCustomer(store);
    } else {
        cout << "1. Выберите покупателя\n";
        for (const auto& customer : store.customers) {
            cout << "   " << customer.id << "  " << customer.name << " · " << customer.email << '\n';
        }
        for (;;) {
            customerId = readNumber("Номер покупателя > ");
            const Customer* buyer = findById(store.customers, customerId);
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
             << formatMoney(sale.total) << ".\n";
    }
}

Sale chooseRegisterSale(Store& store, const vector<CatalogEntry>& catalog) {
    const int selected = store.customers.empty() ? 0 : chooseSaleCustomer(store.customers);
    if (selected < 0) return {};
    int buyer = selected - 1;
    if (selected == 0) {
        registerCustomer(store);
        buyer = static_cast<int>(store.customers.size()) - 1;
    }
    return prepareRegisterSale(store.customers, catalog, buyer);
}

void checkout(Store& store) {
    const auto catalog = getProductsByCategory(store);
    if (!hasStock(catalog)) {
        cout << "На складе нет товаров для продажи. Добавьте товар через каталог (?), затем оформите приход (7).\n";
        return;
    }

    const auto sale = hasInteractiveMenu() ? chooseRegisterSale(store, catalog)
                                           : prepareTextSale(store, catalog);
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
