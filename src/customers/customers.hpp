#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

struct Customer {
    Id id;
    std::string name;
    std::string email;
};

Id addCustomer(sqlite3* db, const std::string& name, const std::string& email);
std::vector<Customer> getCustomers(sqlite3* db);
