#include "input.hpp"

#include <charconv>
#include <limits>
#include <stdexcept>

using namespace std;

int64_t parseNumber(string_view input) {
    if (input.empty() || input.front() == '-') {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    int64_t value = 0;
    // Проверяем также конец строки, чтобы ввод вроде «10шт» не превратился в число 10.
    const auto result = from_chars(input.data(), input.data() + input.size(), value);
    if (result.ec != errc{} || result.ptr != input.data() + input.size()) {
        throw invalid_argument("Введите целое неотрицательное число.");
    }
    return value;
}

Money parsePrice(string_view input) {
    const auto separator = input.find_first_of(",.");
    const Money rubles = parseNumber(input.substr(0, separator));
    // Разбираем дробную часть как целое число: 350,5 и 350,50 дают одинаковую цену.
    Money kopecks = 0;
    if (separator != string_view::npos) {
        const auto fraction = input.substr(separator + 1);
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
