#pragma once

#include <cstdint>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

sqlite3* openDatabase(const std::string& path);
void closeDatabase(sqlite3* db);
void executeSql(sqlite3* db, const char* sql);

// Владеет подготовленным SQL-запросом и освобождает его при выходе из области видимости.
class Statement {
public:
    Statement(sqlite3* db, const char* sql);
    ~Statement();
    // Запрос имеет одного владельца: копия могла бы дважды освободить один указатель SQLite.
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bind(int index, std::int64_t value);
    void bind(int index, const std::string& value);
    // true — доступна очередная строка SELECT; false — выборка закончилась.
    bool next();
    void execute();
    int columnCount() const;
    const char* columnName(int column) const;
    bool isText(int column) const;
    std::int64_t integer(int column) const;
    std::string text(int column) const;

private:
    sqlite3_stmt* statement_ = nullptr;
};

class Transaction {
public:
    explicit Transaction(sqlite3* db, bool write = true);
    ~Transaction();
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;

    void commit();

private:
    sqlite3* db_;
    // Деструктору нужен этот признак, чтобы откатывать только незавершённую транзакцию.
    bool active_ = true;
};
