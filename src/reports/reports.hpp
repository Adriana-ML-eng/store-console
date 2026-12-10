#pragma once

#include "../types.hpp"
#include <filesystem>
#include <iosfwd>
#include <string>

struct Store;

// Например, 35050 копеек превращаются в строку «350,50 ₽».
std::string formatMoney(Money amount);
// Один формат чека используется и для консоли, и для сохранения в текстовом файле.
void writeReceipt(std::ostream& out, const Store& store, Id orderId);
bool saveReceipt(const Store& store, Id orderId, const std::filesystem::path& path,
                 std::ostream* display = nullptr);
// Возвращает false при неудачной записи файла. Данные берутся из текущего состояния магазина.
bool exportShop(const Store& store, const std::filesystem::path& path);
