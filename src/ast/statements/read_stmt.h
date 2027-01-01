#pragma once

#include <ostream>
#include <string>
#include <utility>

#include "json_format.h"
#include "stmt.h"


class ReadStmt : public Stmt {
public:
    ReadStmt(std::string name)
        : variable_name_(std::move(name))
    {}

    void show(std::ostream& os) const {
        os << "{\"" << json_format::READ << "\":\"" << variable_name_ << "\"}";
    }

    const std::string& get_variable_name() const {
        return variable_name_;
    }

    void execute(sil::ast_interp::Interpreter& interpreter) const override {
        interpreter.Visit(*this);
    }
private:
    std::string variable_name_;
};
