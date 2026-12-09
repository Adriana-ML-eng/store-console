#pragma once

#include "../types.hpp"
#include <filesystem>
#include <iosfwd>
#include <string>

struct sqlite3;

// Например, 35050 копеек превращаются в строку «350,50 ₽».
std::string formatMoney(Money amount);
// Один формат чека используется и для консоли, и для сохранения в текстовом файле.
void writeReceipt(std::ostream& out, sqlite3* db, Id orderId);
bool saveReceipt(sqlite3* db, Id orderId, const std::filesystem::path& path,
                 std::ostream* display = nullptr);
// Возвращает false при неудачной записи файла. Ошибки чтения SQLite передаются исключениями.
bool exportShop(sqlite3* db, const std::filesystem::path& path);
