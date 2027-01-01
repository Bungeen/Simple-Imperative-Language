#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

template<class... Ts> struct Overload : Ts... { using Ts::operator()...; };
template<class... Ts> Overload(Ts...) -> Overload<Ts...>;

class Value;
using List = std::vector<Value>;

namespace sil::ast_interp {
struct FunctionDef;
} // namespace sil::ast_interp

struct FunRef {
    std::string label;
    std::size_t args_count = 0;
};

struct Sexp {
    std::string tag;
    List values;
};

using ValueBase = std::variant<
    std::int64_t,
    std::shared_ptr<std::string>,
    std::shared_ptr<List>,
    std::shared_ptr<Sexp>,
    std::shared_ptr<sil::ast_interp::FunctionDef>,
    FunRef
>;

class Value : public ValueBase {
public:
    using ValueBase::ValueBase;

    bool to_bool() const {
        auto operations = Overload{
            [](auto) -> bool {
                throw std::logic_error("Object of this type cannot be interpreted as bool");
            },
            [](std::int64_t val) -> bool { return val != 0; },
            [](const std::shared_ptr<std::string>& val) -> bool { return !val->empty(); },
            [](const std::shared_ptr<List>& val) -> bool { return !val->empty(); },
            [](const std::shared_ptr<Sexp>& val) -> bool { return !val->values.empty(); },
        };
        return std::visit(operations, *this);
    }

    explicit operator bool() const {
        return to_bool();
    }
};
