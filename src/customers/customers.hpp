#pragma once

#include "../types.hpp"
#include <string>

struct Store;

struct Customer {
    // Идентификатор записи в customers. В orders это значение попадёт в customer_id.
    Id id;
    std::string name;
    std::string email;
};

Id addCustomer(Store& store, const std::string& name, const std::string& email);
const Customer& requireCustomer(const Store& store, Id customerId);
