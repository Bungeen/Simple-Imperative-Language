#pragma once

#include <string>
#include <string_view>

#include "output_provider.h"
#include "value.h"

namespace sil {

std::string_view trim(std::string_view input);
Value parse_input(std::string input);
void print_value(const Value& to_print, OutputProvider& output_provider, bool top_level = true);

} // namespace sil
