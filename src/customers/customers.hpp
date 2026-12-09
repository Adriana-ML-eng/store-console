#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct sqlite3;

// ID покупателя связывает запись с заказами; имя и почта используются для выбора в меню.
struct Customer {
    // Идентификатор записи в customers. В orders это значение попадёт в customer_id.
    Id id;
    std::string name;
    std::string email;
};

Id addCustomer(sqlite3* db, const std::string& name, const std::string& email);
// Возвращает копии записей, которые консоль может читать после завершения SQL-запроса.
std::vector<Customer> getCustomers(sqlite3* db);
