#include "customers.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>

using namespace std;

// Почту проверяет ограничение UNIQUE в базе. При успехе ID доступен сразу на том же соединении.
Id addCustomer(sqlite3* db, const string& name, const string& email) {
    // id в списке полей пропущен: следующий свободный номер назначит SQLite.
    Statement query(db, "INSERT INTO customers(name, email) VALUES (?, ?)");
    query.bind(1, name);
    query.bind(2, email);
    // Именно здесь SQLite проверяет уникальность почты. Исключение прерывает функцию до выдачи ID.
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

// Порядок по ID помогает найти одного и того же покупателя при следующем запуске.
vector<Customer> getCustomers(sqlite3* db) {
    Statement query(db, "SELECT id, name, email FROM customers ORDER BY id");
    // Начинаем с пустого списка. Если таблица пуста, цикл пропускается и меню получает пустой vector.
    vector<Customer> customers;
    while (query.next()) {
        // Поля структуры заполняем слева направо по SELECT: номер, имя, адрес почты.
        customers.push_back({query.integer(0), query.text(1), query.text(2)});
    }
    return customers;
}
