#include "calls_stack.h"

#include <stdexcept>
#include <utility>

namespace sil::vm {

const Value& CallsStack::Get(const Location& loc) const {
    return std::visit(Overload{
        [this](const GlobLoc& glob) -> const Value& {
            auto it = globals_.find(glob.name);
            if (it == globals_.end()) {
                throw std::logic_error("tried to use undeclared variable: " + glob.name);
            }
            return it->second;
        },
        [this](const ArgLoc& arg) -> const Value& {
            if (frames_.empty() || !frames_.back().initialized) {
                throw std::logic_error("tried to access argument without an active frame");
            }
            if (arg.index >= frames_.back().args.size()) {
                throw std::out_of_range("argument index out of range");
            }
            return frames_.back().args[arg.index];
        },
        [this](const LocalLoc& local) -> const Value& {
            if (frames_.empty() || !frames_.back().initialized) {
                throw std::logic_error("tried to access local without an active frame");
            }
            if (local.index >= frames_.back().locals.size()) {
                throw std::out_of_range("local index out of range");
            }
            return frames_.back().locals[local.index];
        }
    }, loc);
}

void CallsStack::Set(const Location& loc, Value value) {
    std::visit(Overload{
        [this, &value](const GlobLoc& glob) {
            globals_[glob.name] = std::move(value);
        },
        [this, &value](const ArgLoc& arg) {
            if (frames_.empty() || !frames_.back().initialized) {
                throw std::logic_error("tried to store argument without an active frame");
            }
            if (arg.index >= frames_.back().args.size()) {
                throw std::out_of_range("argument index out of range");
            }
            frames_.back().args[arg.index] = std::move(value);
        },
        [this, &value](const LocalLoc& local) {
            if (frames_.empty() || !frames_.back().initialized) {
                throw std::logic_error("tried to store local without an active frame");
            }
            if (local.index >= frames_.back().locals.size()) {
                throw std::out_of_range("local index out of range");
            }
            frames_.back().locals[local.index] = std::move(value);
        }
    }, loc);
}

void CallsStack::PushPendingCall(std::size_t return_pc, std::size_t expected_args) {
    CallFrame frame;
    frame.return_pc = return_pc;
    frame.expected_args = expected_args;
    frame.has_return_pc = true;
    frame.initialized = false;
    frames_.push_back(std::move(frame));
}

void CallsStack::BeginFrame(std::size_t args_count, std::vector<Value> args,
                            std::size_t locals_count, std::size_t stack_base) {
    if (args.size() != args_count) {
        throw std::logic_error("argument vector size mismatch in BEGIN");
    }

    if (!frames_.empty() && !frames_.back().initialized) {
        CallFrame& frame = frames_.back();
        if (frame.expected_args != args_count) {
            throw std::logic_error("argument count mismatch in function call");
        }
        frame.args = std::move(args);
        frame.locals.assign(locals_count, Value(static_cast<std::int64_t>(0)));
        frame.stack_base = stack_base;
        frame.initialized = true;
        return;
    }

    CallFrame frame;
    frame.args = std::move(args);
    frame.locals.assign(locals_count, Value(static_cast<std::int64_t>(0)));
    frame.stack_base = stack_base;
    frame.has_return_pc = false;
    frame.initialized = true;
    frames_.push_back(std::move(frame));
}

bool CallsStack::HasActiveFrame() const {
    return !frames_.empty();
}

CallFrame CallsStack::PopFrame() {
    if (frames_.empty()) {
        throw std::logic_error("tried to pop from empty call stack");
    }
    CallFrame frame = std::move(frames_.back());
    frames_.pop_back();
    return frame;
}

} // namespace sil::vm
