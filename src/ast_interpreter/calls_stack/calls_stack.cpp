#include "calls_stack.h"

#include <stdexcept>
#include <utility>

namespace sil::ast_interp {

CallsStack::CallsStack()
    : frames_(1, FunctionCall())
{
    frames_[0].push_back(Scope{});
}

Value& CallsStack::Get(const std::string& id) {
    for (auto call_it = frames_.rbegin(); call_it != frames_.rend(); ++call_it) {
        for (auto scope_it = call_it->rbegin(); scope_it != call_it->rend(); ++scope_it) {
            if (scope_it->contains(id)) {
                return scope_it->at(id);
            }
        }
    }

    throw std::logic_error("tried to use undeclared variable: " + id);
}

bool CallsStack::Contains(const std::string& id) {
    for (auto call_it = frames_.rbegin(); call_it != frames_.rend(); ++call_it) {
        for (auto scope_it = call_it->rbegin(); scope_it != call_it->rend(); ++scope_it) {
            if (scope_it->contains(id)) {
                return true;
            }
        }
    }

    return false;
}

void CallsStack::AddFunction() {
    frames_.push_back(FunctionCall());
    AddScope();
}

void CallsStack::AddScope() {
    frames_.back().push_back(Scope{});
}

void CallsStack::SetValueForFunction(const std::string& id, Value value) {
    for (auto call_it = frames_.rbegin(); call_it != frames_.rend(); ++call_it) {
        for (auto scope_it = call_it->rbegin(); scope_it != call_it->rend(); ++scope_it) {
            if (scope_it->contains(id)) {
                scope_it->at(id) = std::move(value);
                return;
            }
        }
    }

    frames_.back()[0][id] = std::move(value);
}

void CallsStack::SetValueForScope(const std::string& id, Value value) {
    frames_.back().back()[id] = std::move(value);
}

void CallsStack::RemoveScope() {
    frames_.back().pop_back();
}

void CallsStack::RemoveFunction() {
    frames_.pop_back();
}

} // namespace sil::ast_interp
