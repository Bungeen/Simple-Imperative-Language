#include "value_io.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace sil {

namespace {

std::pair<Value, std::string_view> parse_impl(std::string_view input);

std::pair<Value, std::string_view> parse_num(std::string_view input) {
    std::int64_t value = 0;
    auto [ptr, ec] = std::from_chars(input.data(), input.data() + input.size(), value);
    if (ec != std::errc()) {
        throw std::invalid_argument("invalid input");
    }

    std::string_view rest = trim(std::string_view(ptr, input.data() + input.size()));
    return {value, rest};
}

std::pair<Value, std::string_view> parse_string(std::string_view input) {
    std::string_view rest = input.substr(1);
    std::size_t str_end = rest.find('"');
    if (str_end == std::string_view::npos) {
        throw std::invalid_argument("invalid input");
    }

    Value result = std::make_shared<std::string>(rest.substr(0, str_end));
    rest = rest.substr(str_end + 1);
    return {result, rest};
}

std::pair<Value, std::string_view> parse_char(std::string_view input) {
    if (input.size() < 3 || input[2] != '\'') {
        throw std::invalid_argument("invalid input");
    }

    std::int64_t result = static_cast<unsigned char>(input[1]);
    return {result, input.substr(3)};
}

std::pair<List, std::string_view> parse_values(std::string_view input, char stop) {
    List result;
    std::string_view rest = trim(input.substr(1));

    while (true) {
        if (rest.empty()) {
            throw std::invalid_argument("invalid input");
        }
        if (rest[0] == stop) {
            break;
        }

        auto [value, next_rest] = parse_impl(rest);
        result.push_back(std::move(value));

        rest = trim(next_rest);
        if (rest.empty() || (rest[0] != stop && rest[0] != ',')) {
            throw std::invalid_argument("invalid input");
        }
        if (rest[0] == ',') {
            rest = trim(rest.substr(1));
        }
    }

    return {std::move(result), rest.substr(1)};
}

std::pair<Value, std::string_view> parse_array(std::string_view input) {
    auto [result, rest] = parse_values(input, ']');
    return {std::make_shared<List>(std::move(result)), rest};
}

std::pair<Value, std::string_view> parse_sexp_simple(std::string_view input) {
    auto [result, rest] = parse_values(input, '}');

    std::shared_ptr<Sexp> tail = std::make_shared<Sexp>("nil", List());
    for (std::size_t i = result.size(); i > 0; --i) {
        List new_args = List({std::move(result[i - 1]), std::move(tail)});
        tail = std::make_shared<Sexp>("cons", std::move(new_args));
    }

    return {std::move(tail), rest};
}

std::pair<Value, std::string_view> parse_sexp(std::string_view input) {
    std::string tag;
    while (!input.empty() &&
           ((input.front() >= 'A' && input.front() <= 'Z') ||
            (input.front() >= 'a' && input.front() <= 'z'))) {
        tag += input.front();
        input = input.substr(1);
    }

    input = trim(input);
    if (input.empty() || input.front() != '(') {
        throw std::invalid_argument("invalid input");
    }

    auto [values, rest] = parse_values(input, ')');
    return {std::make_shared<Sexp>(std::move(tag), std::move(values)), rest};
}

std::pair<Value, std::string_view> parse_impl(std::string_view input) {
    input = trim(input);
    if (input.empty()) {
        throw std::invalid_argument("invalid input");
    }

    if (input.front() == '[') {
        return parse_array(input);
    }
    if (input.front() >= 'A' && input.front() <= 'Z') {
        return parse_sexp(input);
    }
    if (input.front() == '{') {
        return parse_sexp_simple(input);
    }
    if (input.front() == '"') {
        return parse_string(input);
    }
    if (input.front() == '\'') {
        return parse_char(input);
    }
    return parse_num(input);
}

} // namespace

std::string_view trim(std::string_view input) {
    std::size_t left_bound = input.find_first_not_of(" \t\n\r\v\f");
    if (left_bound == std::string_view::npos) {
        return {};
    }
    std::size_t right_bound = input.find_last_not_of(" \t\n\r\v\f");
    return input.substr(left_bound, right_bound - left_bound + 1);
}

Value parse_input(std::string input) {
    try {
        auto [val, rest] = parse_impl(input);
        if (trim(rest).empty()) {
            return val;
        }
    } catch (...) {
    }

    try {
        std::size_t pos = 0;
        std::int64_t val = std::stoll(input, &pos);
        if (pos == input.size()) {
            return val;
        }
    } catch (...) {
    }

    return std::make_shared<std::string>(std::move(input));
}

void print_value(const Value& to_print, OutputProvider& output_provider, bool top_level) {
    auto op = Overload{
        [](auto) {
            throw std::logic_error("Invalid type for print");
        },
        [&output_provider, top_level](std::int64_t num) {
            output_provider.write(std::to_string(num));
            if (top_level) {
                output_provider.write(" ");
            }
        },
        [&output_provider, top_level](const std::shared_ptr<std::string>& str) {
            output_provider.write(*str);
            if (top_level) {
                output_provider.write(" ");
            }
        },
        [&output_provider, top_level](const std::shared_ptr<List>& list) {
            output_provider.write("[");
            for (std::size_t i = 0; i < list->size(); ++i) {
                if (i > 0) {
                    output_provider.write(", ");
                }
                print_value((*list)[i], output_provider, false);
            }
            output_provider.write("]");
            if (top_level) {
                output_provider.write(" ");
            }
        },
        [&output_provider, top_level](const std::shared_ptr<Sexp>& sexp) {
            output_provider.write(sexp->tag);
            output_provider.write(": [");
            for (std::size_t i = 0; i < sexp->values.size(); ++i) {
                if (i > 0) {
                    output_provider.write(", ");
                }
                print_value(sexp->values[i], output_provider, false);
            }
            output_provider.write("]");
            if (top_level) {
                output_provider.write(" ");
            }
        }
    };
    std::visit(op, to_print);
}

} // namespace sil
