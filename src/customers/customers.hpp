#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

// ID покупателя связывает запись с заказами; имя и почта используются для выбора в меню.
struct Customer {
    Id id;
    std::string name;
    std::string email;
};

Id addCustomer(sqlite3* db, const std::string& name, const std::string& email);
std::vector<Customer> getCustomers(sqlite3* db);
