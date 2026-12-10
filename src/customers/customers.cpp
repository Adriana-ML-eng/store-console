#include "customers.hpp"
#include "../database/database.hpp"

using namespace std;

namespace {
string emailKey(string email) {
    // Как в прежней базе, регистр латинских букв в адресе не влияет на уникальность.
    for (char& letter : email) {
        if (letter >= 'A' && letter <= 'Z') letter = letter - 'A' + 'a';
    }
    return email;
}
}

Id addCustomer(Store& store, const string& name, const string& email) {
    const string key = emailKey(email);
    for (const Customer& customer : store.customers) {
        if (emailKey(customer.email) == key) {
            throw domain_error("Эта почта уже зарегистрирована. Введите другую или / для возврата.");
        }
    }
    const Id id = nextId(store.customers);
    store.customers.push_back({id, name, email});
    return id;
}

const Customer& requireCustomer(const Store& store, Id customerId) {
    const Customer* customer = findById(store.customers, customerId);
    if (!customer) throw runtime_error("Покупатель не найден.");
    return *customer;
}
