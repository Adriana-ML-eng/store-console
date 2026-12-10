#pragma once

#include "../types.hpp"
#include <string>
#include <vector>

struct Store;

// ID покупателя связывает запись с заказами; имя и почта используются для выбора в меню.
struct Customer {
    // Идентификатор записи в customers. В orders это значение попадёт в customer_id.
    Id id;
    std::string name;
    std::string email;
};

Id addCustomer(Store& store, const std::string& name, const std::string& email);
// Возвращает копии записей, которые консоль может читать в консольном меню.
std::vector<Customer> getCustomers(const Store& store);
