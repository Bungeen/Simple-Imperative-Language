#pragma once

#include <cstdint>
#include <ostream>

#include "expression.h"
#include "json_format.h"
#include "value.h"


class Const : public Expr {
public:
    Const(Value value) 
        : value_(value)
    {}

    const Value& get_value() const  {
        return value_;
    }

    Value evaluate(sil::ast_interp::Interpreter& interpreter) const override {
        return interpreter.Visit(*this);
    }

    void show(std::ostream& os) const {
        auto write_value = Overload(
            [&os](auto) {
                os << "{\"" << json_format::CONST << "\":\"inconvertible to string type\"}";
            },
            [&os](const std::shared_ptr<std::string>& str) {
                os << "{\"" << json_format::STRING << "\":\"" << *str << "\"}";
            },
            [&os](std::int64_t num) {
                os << "{\"" << json_format::CONST << "\":" << num << '}';
            }
        );
        std::visit(write_value, value_);
    }
private:
    const Value value_;
};
