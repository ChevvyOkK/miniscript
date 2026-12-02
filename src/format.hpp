#pragma once

#include <string>
#include <string_view>

namespace ms {

// Integral values print without a decimal point; others with 15 significant digits.
std::string formatNumber(double value);

// Wraps text in double quotes and escapes \n \t \r \0 " and backslash.
std::string quoteString(std::string_view text);

}  // namespace ms
