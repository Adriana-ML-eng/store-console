// Магазин Gucci — простая консольная касса в одном файле (уровень примера с кафе).
// Данные лежат рядом с программой в текстовых файлах:
//   categories.txt — категории, по одной в строке
//   products.txt   — "номер_категории<TAB>название"
//   variants.txt   — "номер_модели<TAB>цвет<TAB>размер<TAB>цена<TAB>остаток"
//   customers.txt  — "имя<TAB>почта"
//   shop.txt       — чек последней покупки

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
using namespace std;

// ---------------------------------------------------------
// Данные
// ---------------------------------------------------------

struct Category {
    string name;
};

struct Product {
    int category;   // номер категории, начиная с 1
    string name;
};

struct Variant {
    int product;    // номер модели, начиная с 1
    string color;
    string size;
    int price;      // рубли
    int stock;
};

struct Customer {
    string name;
    string email;
};

struct CartLine {
    int variant;    // номер варианта, начиная с 1
    int qty;
};

struct Store {
    vector<Category> categories;
    vector<Product> products;
    vector<Variant> variants;
    vector<Customer> customers;
};

const char* F_CATEGORIES = "categories.txt";
const char* F_PRODUCTS = "products.txt";
const char* F_VARIANTS = "variants.txt";
const char* F_CUSTOMERS = "customers.txt";
const char* F_RECEIPT = "shop.txt";

// ---------------------------------------------------------
// Файлы и мелкие помощники
// ---------------------------------------------------------

bool fileExists(const string& name) {
    ifstream file(name);
    return file.is_open();
}

vector<string> split(const string& line) {
    vector<string> parts;
    string part;
    for (char c : line) {
        if (c == '\t') {
            parts.push_back(part);
            part.clear();
        }
        else {
            part += c;
        }
    }
    parts.push_back(part);
    return parts;
}

bool loadLines(const string& name, vector<string>& lines) {
    lines.clear();
    ifstream file(name);
    if (!file.is_open()) return false;
    string line;
    while (getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) lines.push_back(line);
    }
    return true;
}

void saveLines(const string& name, const vector<string>& lines) {
    ofstream file(name, ios::binary);
    if (!file.is_open()) {
        cout << "Не удалось записать " << name << endl;
        return;
    }
    for (const string& line : lines) file << line << '\n';
}

bool toInt(const string& text, int& value) {
    if (text.empty()) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    try {
        value = stoi(text);
    }
    catch (...) {
        return false;
    }
    return true;
}

string rubles(int price) {
    return to_string(price) + " ₽";
}

bool validName(const string& name) {
    if (name.empty()) return false;
    for (unsigned char c : name) {
        if (c >= 0x80) continue;   // кириллица в UTF-8 занимает два байта
        const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!letter && c != ' ' && c != '-') return false;
    }
    return true;
}

bool validEmail(const string& email) {
    const size_t at = email.find('@');
    if (at == string::npos || at == 0 || at + 1 >= email.size()) return false;
    if (email.find(' ') != string::npos) return false;
    return email.find('.', at + 1) != string::npos;
}

// ---------------------------------------------------------
// Загрузка и сохранение
// ---------------------------------------------------------

void loadCategories(Store& s) {
    vector<string> lines;
    if (!loadLines(F_CATEGORIES, lines)) return;
    for (const string& line : lines) {
        s.categories.push_back({ line });
    }
}

void loadProducts(Store& s) {
    vector<string> lines;
    if (!loadLines(F_PRODUCTS, lines)) return;
    for (const string& line : lines) {
        const vector<string> parts = split(line);
        int category = 0;
        if (parts.size() < 2) continue;
        if (!toInt(parts[0], category)) continue;
        s.products.push_back({ category, parts[1] });
    }
}

void loadVariants(Store& s) {
    vector<string> lines;
    if (!loadLines(F_VARIANTS, lines)) return;
    for (const string& line : lines) {
        const vector<string> parts = split(line);
        int product = 0;
        int price = 0;
        int stock = 0;
        if (parts.size() < 5) continue;
        if (!toInt(parts[0], product)) continue;
        if (!toInt(parts[3], price)) continue;
        if (!toInt(parts[4], stock)) continue;
        s.variants.push_back({ product, parts[1], parts[2], price, stock });
    }
}

void loadCustomers(Store& s) {
    vector<string> lines;
    if (!loadLines(F_CUSTOMERS, lines)) return;
    for (const string& line : lines) {
        const vector<string> parts = split(line);
        if (parts.size() < 2) continue;
        s.customers.push_back({ parts[0], parts[1] });
    }
}

void saveStore(const Store& s) {
    vector<string> categories;
    for (const Category& c : s.categories) categories.push_back(c.name);
    saveLines(F_CATEGORIES, categories);

    vector<string> products;
    for (const Product& p : s.products) {
        products.push_back(to_string(p.category) + "\t" + p.name);
    }
    saveLines(F_PRODUCTS, products);

    vector<string> variants;
    for (const Variant& v : s.variants) {
        variants.push_back(to_string(v.product) + "\t" + v.color + "\t" + v.size + "\t" +
            to_string(v.price) + "\t" + to_string(v.stock));
    }
    saveLines(F_VARIANTS, variants);

    vector<string> customers;
    for (const Customer& c : s.customers) {
        customers.push_back(c.name + "\t" + c.email);
    }
    saveLines(F_CUSTOMERS, customers);
}

void seedStore(Store& s) {
    s.categories = { { "Сумки" },{ "Обувь" },{ "Аксессуары" },{ "Одежда" } };
    s.products = {
        { 1, "Сумка Jackie" },
        { 1, "Сумка GG Marmont" },
        { 2, "Лоферы Horsebit" },
        { 2, "Кеды Ace" },
        { 3, "Ремень Double G" },
        { 3, "Платок Flora" },
        { 3, "Картхолдер GG" },
        { 4, "Поло Web" },
    };
    s.variants = {
        { 1, "Бордовый", "Средняя", 165000, 3 },
        { 1, "Чёрный", "Мини", 125000, 4 },
        { 2, "Пудровый", "Малая", 148000, 4 },
        { 3, "Чёрный", "41", 76000, 5 },
        { 3, "Чёрный", "42", 76000, 6 },
        { 4, "Белый", "38", 59500, 7 },
        { 4, "Белый", "42", 59500, 5 },
        { 5, "Коньячный", "90 см", 38500, 8 },
        { 6, "Изумрудный", "70 × 70 см", 24000, 6 },
        { 7, "Бежевый", "Компактный", 21500, 9 },
        { 8, "Молочный", "M", 42000, 5 },
        { 8, "Тёмно-синий", "L", 42000, 4 },
    };
}

// ---------------------------------------------------------
// Ввод
// ---------------------------------------------------------

string readText(const char* prompt) {
    cout << prompt << flush;
    string text;
    if (!getline(cin, text)) {
        cout << endl << "Ввод завершён." << endl;
        exit(0);
    }
    if (!text.empty() && text.back() == '\r') text.pop_back();
    return text;
}

int readNumber(const char* prompt) {
    for (;;) {
        const string text = readText(prompt);
        int value = 0;
        if (toInt(text, value)) return value;
        cout << "Введите целое неотрицательное число." << endl;
    }
}

int readNumberInRange(const char* prompt, int low, int high) {
    for (;;) {
        const int value = readNumber(prompt);
        if (value >= low && value <= high) return value;
        cout << "Выберите номер от " << low << " до " << high << "." << endl;
    }
}

// ---------------------------------------------------------
// Каталог
// ---------------------------------------------------------

void showCategories(const Store& s) {
    cout << "Категории:" << endl;
    for (size_t i = 0; i < s.categories.size(); ++i) {
        cout << i + 1 << ". " << s.categories[i].name << endl;
    }
}

void showProduct(const Store& s, int productIndex) {
    const Product& p = s.products[productIndex];
    cout << p.name;
    if (p.category >= 1 && p.category <= (int)s.categories.size()) {
        cout << " (" << s.categories[p.category - 1].name << ")";
    }
}

void showVariants(const Store& s) {
    for (size_t i = 0; i < s.variants.size(); ++i) {
        const Variant& v = s.variants[i];
        cout << i + 1 << ". ";
        if (v.product >= 1 && v.product <= (int)s.products.size()) {
            cout << s.products[v.product - 1].name;
        }
        cout << " · " << v.color << " · " << v.size << " · " << rubles(v.price)
            << " · на складе " << v.stock << " шт." << endl;
    }
}

void addCategory(Store& s) {
    const string name = readText("Название категории: ");
    if (!validName(name)) {
        cout << "Название должно состоять из букв, пробелов и дефиса." << endl;
        return;
    }
    s.categories.push_back({ name });
    saveStore(s);
    cout << "Категория №" << s.categories.size() << " добавлена." << endl;
}

void addProduct(Store& s) {
    if (s.categories.empty()) {
        cout << "Сначала добавьте категорию." << endl;
        return;
    }
    showCategories(s);
    const int category = readNumberInRange("Номер категории: ", 1, (int)s.categories.size());
    const string name = readText("Название модели: ");
    if (name.empty()) {
        cout << "Название не может быть пустым." << endl;
        return;
    }
    s.products.push_back({ category, name });
    saveStore(s);
    cout << "Модель №" << s.products.size() << " добавлена." << endl;
}

void addVariant(Store& s) {
    if (s.products.empty()) {
        cout << "Сначала добавьте модель." << endl;
        return;
    }
    for (size_t i = 0; i < s.products.size(); ++i) {
        cout << i + 1 << ". ";
        showProduct(s, (int)i);
        cout << endl;
    }
    const int product = readNumberInRange("Номер модели: ", 1, (int)s.products.size());
    const string color = readText("Цвет: ");
    const string size = readText("Размер: ");
    const int price = readNumber("Цена в рублях: ");
    if (price <= 0) {
        cout << "Цена должна быть больше нуля." << endl;
        return;
    }
    s.variants.push_back({ product, color, size, price, 0 });
    saveStore(s);
    cout << "Вариант №" << s.variants.size() << " добавлен." << endl;
}

void showCatalog(const Store& s) {
    if (s.products.empty()) {
        cout << "Каталог пуст." << endl;
        return;
    }
    showCategories(s);
    for (size_t i = 0; i < s.products.size(); ++i) {
        cout << i + 1 << ". ";
        showProduct(s, (int)i);
        cout << endl;
        bool hasVariants = false;
        for (size_t k = 0; k < s.variants.size(); ++k) {
            const Variant& v = s.variants[k];
            if (v.product != (int)i + 1) continue;
            hasVariants = true;
            cout << "   " << k + 1 << ". " << v.color << " · " << v.size << " · "
                << rubles(v.price) << " · " << v.stock << " шт." << endl;
        }
        if (!hasVariants) cout << "   без вариантов" << endl;
    }
}

// ---------------------------------------------------------
// Покупатели
// ---------------------------------------------------------

void registerCustomer(Store& s) {
    const string name = readText("Имя: ");
    if (!validName(name)) {
        cout << "Имя должно состоять из букв, пробелов и дефиса." << endl;
        return;
    }
    const string email = readText("Электронная почта: ");
    if (!validEmail(email)) {
        cout << "Введите почту вида name@example.com." << endl;
        return;
    }
    s.customers.push_back({ name, email });
    saveStore(s);
    cout << "Покупатель №" << s.customers.size() << " зарегистрирован." << endl;
}

void showCustomers(const Store& s) {
    if (s.customers.empty()) {
        cout << "Покупателей пока нет." << endl;
        return;
    }
    for (size_t i = 0; i < s.customers.size(); ++i) {
        cout << i + 1 << ". " << s.customers[i].name << " · " << s.customers[i].email << endl;
    }
}

int chooseCustomer(Store& s) {
    showCustomers(s);
    const int number = readNumberInRange("Номер покупателя (0 — регистрация): ", 0, (int)s.customers.size());
    if (number == 0) {
        registerCustomer(s);
        return (int)s.customers.size();
    }
    return number;
}

// ---------------------------------------------------------
// Склад
// ---------------------------------------------------------

void receiveStock(Store& s) {
    if (s.variants.empty()) {
        cout << "Сначала добавьте вариант." << endl;
        return;
    }
    showVariants(s);
    const int number = readNumberInRange("Номер варианта: ", 1, (int)s.variants.size());
    const int qty = readNumber("Количество: ");
    if (qty <= 0) {
        cout << "Количество должно быть больше нуля." << endl;
        return;
    }
    s.variants[number - 1].stock += qty;
    saveStore(s);
    cout << "Остаток: " << s.variants[number - 1].stock << " шт." << endl;
}

void writeOffStock(Store& s) {
    if (s.variants.empty()) {
        cout << "Сначала добавьте вариант." << endl;
        return;
    }
    showVariants(s);
    const int number = readNumberInRange("Номер варианта: ", 1, (int)s.variants.size());
    const int qty = readNumber("Количество: ");
    if (qty <= 0) {
        cout << "Количество должно быть больше нуля." << endl;
        return;
    }
    Variant& v = s.variants[number - 1];
    if (qty > v.stock) {
        cout << "Недостаточно товара. В наличии: " << v.stock << " шт." << endl;
        return;
    }
    v.stock -= qty;
    saveStore(s);
    cout << "Остаток: " << v.stock << " шт." << endl;
}

void showStock(const Store& s) {
    if (s.variants.empty()) {
        cout << "Вариантов пока нет." << endl;
        return;
    }
    showVariants(s);
}

// ---------------------------------------------------------
// Покупка
// ---------------------------------------------------------

int cartQty(const vector<CartLine>& cart, int variant) {
    for (const CartLine& line : cart) {
        if (line.variant == variant) return line.qty;
    }
    return 0;
}

void setCartQty(vector<CartLine>& cart, int variant, int qty) {
    for (size_t i = 0; i < cart.size(); ++i) {
        if (cart[i].variant != variant) continue;
        if (qty == 0) cart.erase(cart.begin() + i);
        else cart[i].qty = qty;
        return;
    }
    if (qty > 0) cart.push_back({ variant, qty });
}

int cartTotal(const Store& s, const vector<CartLine>& cart) {
    int total = 0;
    for (const CartLine& line : cart) {
        total += s.variants[line.variant - 1].price * line.qty;
    }
    return total;
}

void showCart(const Store& s, const vector<CartLine>& cart) {
    cout << "Корзина:" << endl;
    if (cart.empty()) cout << "  пусто" << endl;
    for (const CartLine& line : cart) {
        const Variant& v = s.variants[line.variant - 1];
        cout << "  " << line.variant << ". " << v.color << " · " << v.size << " × " << line.qty
            << " = " << rubles(v.price * line.qty) << endl;
    }
    cout << "Итого: " << rubles(cartTotal(s, cart)) << endl;
}

void addToCart(Store& s, vector<CartLine>& cart) {
    showVariants(s);
    const int number = readNumberInRange("Номер варианта: ", 1, (int)s.variants.size());
    const int qty = readNumber("Количество: ");
    if (qty <= 0) {
        cout << "Количество должно быть больше нуля." << endl;
        return;
    }
    const Variant& v = s.variants[number - 1];
    const int inCart = cartQty(cart, number);
    if (qty > v.stock - inCart) {
        cout << "Недостаточно товара. Можно добавить: " << v.stock - inCart << " шт." << endl;
        return;
    }
    setCartQty(cart, number, inCart + qty);
}

void removeFromCart(Store& s, vector<CartLine>& cart) {
    showCart(s, cart);
    if (cart.empty()) return;
    const int number = readNumberInRange("Номер варианта: ", 1, (int)s.variants.size());
    const int qty = readNumber("Количество: ");
    const int inCart = cartQty(cart, number);
    if (qty <= 0 || qty > inCart) {
        cout << "В корзине нет такого количества." << endl;
        return;
    }
    setCartQty(cart, number, inCart - qty);
}

void checkout(Store& s, const vector<CartLine>& cart, int customer) {
    if (cart.empty()) {
        cout << "Корзина пуста." << endl;
        return;
    }
    for (const CartLine& line : cart) {
        if (line.qty > s.variants[line.variant - 1].stock) {
            cout << "Товара не хватает на складе. Оформите покупку заново." << endl;
            return;
        }
    }

    string receipt = "Чек\nПокупатель: " + s.customers[customer - 1].name + "\n";
    int total = 0;
    for (const CartLine& line : cart) {
        Variant& v = s.variants[line.variant - 1];
        const int sum = v.price * line.qty;
        total += sum;
        receipt += v.color + " · " + v.size + " × " + to_string(line.qty) +
            " × " + rubles(v.price) + " = " + rubles(sum) + "\n";
        v.stock -= line.qty;
    }
    receipt += "Итого: " + rubles(total) + "\n";

    saveStore(s);
    ofstream file(F_RECEIPT);
    if (file.is_open()) file << receipt;
    cout << receipt;
}

void purchase(Store& s) {
    if (s.variants.empty()) {
        cout << "Нет товаров для продажи." << endl;
        return;
    }
    int customer = 0;
    while (customer == 0) {
        customer = chooseCustomer(s);
        if (s.customers.empty()) {
            cout << "Покупатель не зарегистрирован." << endl;
            return;
        }
    }

    vector<CartLine> cart;
    for (;;) {
        showCart(s, cart);
        cout << "1. Добавить товар" << endl;
        cout << "2. Убрать товар" << endl;
        cout << "3. Оформить покупку" << endl;
        cout << "0. Отмена" << endl;
        const int choice = readNumberInRange("Выбор: ", 0, 3);
        if (choice == 0) return;
        if (choice == 1) addToCart(s, cart);
        if (choice == 2) removeFromCart(s, cart);
        if (choice == 3) {
            checkout(s, cart, customer);
            return;
        }
    }
}

// ---------------------------------------------------------
// Меню
// ---------------------------------------------------------

void showMenu() {
    cout << endl;
    cout << "=== МАГАЗИН GUCCI ===" << endl;
    cout << "1. Добавить категорию" << endl;
    cout << "2. Добавить модель" << endl;
    cout << "3. Добавить вариант" << endl;
    cout << "4. Каталог" << endl;
    cout << "5. Регистрация покупателя" << endl;
    cout << "6. Покупатели" << endl;
    cout << "7. Приход" << endl;
    cout << "8. Списание" << endl;
    cout << "9. Остаток" << endl;
    cout << "10. Новая покупка" << endl;
    cout << "0. Выход" << endl;
}

int main() {
    Store store;
    if (!fileExists(F_VARIANTS)) {
        seedStore(store);
        saveStore(store);
        cout << "Создан стартовый каталог." << endl;
    }
    else {
        loadCategories(store);
        loadProducts(store);
        loadVariants(store);
        loadCustomers(store);
    }

    for (;;) {
        showMenu();
        const int choice = readNumberInRange("Ваш выбор: ", 0, 10);
        if (choice == 0) break;
        if (choice == 1) addCategory(store);
        if (choice == 2) addProduct(store);
        if (choice == 3) addVariant(store);
        if (choice == 4) showCatalog(store);
        if (choice == 5) registerCustomer(store);
        if (choice == 6) showCustomers(store);
        if (choice == 7) receiveStock(store);
        if (choice == 8) writeOffStock(store);
        if (choice == 9) showStock(store);
        if (choice == 10) purchase(store);
    }
    cout << "До свидания!" << endl;
    return 0;
}
