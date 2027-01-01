#pragma once

#include <ostream>

#include "json_format.h"
#include "stmt.h"


class SkipStmt : public Stmt {
public:
    void show(std::ostream& os) const {
        os << "{\"" << json_format::SKIP << "\":null}";
    }

    void execute(sil::ast_interp::Interpreter& interpreter) const override {
        interpreter.Visit(*this);
    }
};
