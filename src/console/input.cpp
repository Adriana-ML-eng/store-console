#include "input.hpp"

#include <limits>
#include <stdexcept>

using namespace std;

int64_t parseNumber(const string& input) {
    if (input.empty()) {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    int64_t value = 0;
    for (char symbol : input) {
        if (symbol < '0' || symbol > '9') {
            throw invalid_argument("Введите целое неотрицательное число.");
        }
        const int digit = symbol - '0';
        // Проверяем, поместится ли число после добавления цифры справа.
        if (value > (numeric_limits<int64_t>::max() - digit) / 10) {
            throw invalid_argument("Введите целое неотрицательное число.");
        }
        value = value * 10 + digit;
    }
    return value;
}

Money parsePrice(const string& input) {
    const size_t separator = input.find_first_of(",.");
    const Money rubles = parseNumber(input.substr(0, separator));
    // Разбираем дробную часть как целое число: 350,5 и 350,50 дают одинаковую цену.
    Money kopecks = 0;
    if (separator != string::npos) {
        const string fraction = input.substr(separator + 1);
        if (fraction.empty() || fraction.size() > 2) {
            throw invalid_argument("Укажите одну или две цифры после разделителя.");
        }
        kopecks = parseNumber(fraction) * (fraction.size() == 1 ? 10 : 1);
    }
    // Цена хранится в копейках. Проверка гарантирует, что умножение рублей на 100 поместится в Money.
    if (rubles > (numeric_limits<Money>::max() - kopecks) / 100) {
        throw overflow_error("Цена слишком велика.");
    }
    return rubles * 100 + kopecks;
}
