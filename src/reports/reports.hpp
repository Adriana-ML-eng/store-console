#pragma once

#include "../types.hpp"
#include <string>

struct Store;

std::string formatMoney(Money amount);
bool saveReceipt(const Store& store, Id orderId, const std::string& path, std::string& text);
bool exportShop(const Store& store, const std::string& path);
