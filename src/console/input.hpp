#pragma once

#include "../types.hpp"
#include <string_view>

std::int64_t parseNumber(std::string_view input);
Money parsePrice(std::string_view input);
