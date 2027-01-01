#pragma once

#include <ostream>
#include <string>
#include <utility>

#include "json_format.h"
#include "pattern.h"


class WildcardPattern : public Pattern {
public:
    WildcardPattern() {}

    bool check(sil::ast_interp::Interpreter& interpreter, const Value& value) const override {
        return interpreter.Visit(*this, value);
    }

    void show(std::ostream& os) const {
        os << json_format::PATTERN << ": {\"" << json_format::WILDCARD << "\": []}";
    }
};