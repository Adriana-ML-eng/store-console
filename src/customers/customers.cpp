#include "customers.hpp"
#include "../database/database.hpp"

#include <sqlite3.h>

Id addCustomer(sqlite3* db, const std::string& name, const std::string& email) {
    Statement query(db, "INSERT INTO customers(name, email) VALUES (?, ?)");
    query.bind(1, name);
    query.bind(2, email);
    query.execute();
    return sqlite3_last_insert_rowid(db);
}

std::vector<Customer> getCustomers(sqlite3* db) {
    Statement query(db, "SELECT id, name, email FROM customers ORDER BY id");
    std::vector<Customer> customers;
    while (query.next()) {
        customers.push_back({query.integer(0), query.text(1), query.text(2)});
    }
    return customers;
}
