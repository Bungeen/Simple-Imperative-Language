#pragma once

#include <memory>

#include "interpreter.h"
#include "node.h"

class Stmt : public Node {
public:
    virtual void execute(sil::ast_interp::Interpreter& interpreter) const = 0;
};

using StmtPtr = std::unique_ptr<Stmt>;
