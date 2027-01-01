#pragma once

#include <ostream>
#include <string>
#include <utility>

#include "json_format.h"
#include "pattern.h"


class StringPattern : public Pattern {
public:
    StringPattern(std::string value) 
        : value_(std::move(value))
    {}

    bool check(sil::ast_interp::Interpreter& interpreter, const Value& value) const override {
        return interpreter.Visit(*this, value);
    }

    void show(std::ostream& os) const {
        os << json_format::PATTERN << ": \"" << value_ << "\"";
    }

    const std::string& get_value() const {
        return value_;
    }
private:
    std::string value_;
};