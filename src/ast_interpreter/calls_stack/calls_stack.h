#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "value.h"

class Stmt;

namespace sil::ast_interp {

struct FunctionDef {
    std::string name;
    std::vector<std::string> params;
    std::shared_ptr<Stmt> body;
};

class CallsStack {
public:
    using Scope = std::unordered_map<std::string, Value>;
    using FunctionCall = std::vector<Scope>;

    CallsStack();

    Value& Get(const std::string& id);
    bool Contains(const std::string& id);
    void AddFunction();
    void AddScope();
    void SetValueForScope(const std::string& id, Value value);
    void SetValueForFunction(const std::string& id, Value value);
    void RemoveScope();
    void RemoveFunction();

private:
    std::vector<FunctionCall> frames_;
};

} // namespace sil::ast_interp
