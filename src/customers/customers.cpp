#include "customers.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>

using namespace std;

// Почту проверяет ограничение UNIQUE в базе. При успехе ID доступен сразу на том же соединении.
Id addCustomer(sqlite3* db, const string& name, const string& email) {
    Statement query(db, "INSERT INTO customers(name, email) VALUES (?, ?)");
    query.bind(1, name);
    query.bind(2, email);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

// Порядок по ID помогает найти одного и того же покупателя при следующем запуске.
vector<Customer> getCustomers(sqlite3* db) {
    Statement query(db, "SELECT id, name, email FROM customers ORDER BY id");
    vector<Customer> customers;
    while (query.next()) {
        customers.push_back({query.integer(0), query.text(1), query.text(2)});
    }
    return customers;
}
