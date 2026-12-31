#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "command.h"
#include "value.h"

namespace sil::vm {

struct CallFrame {
    std::vector<Value> args;
    std::vector<Value> locals;
    std::size_t return_pc = 0;
    std::size_t expected_args = 0;
    std::size_t stack_base = 0;
    bool has_return_pc = false;
    bool initialized = false;
};

class CallsStack {
public:
    CallsStack() = default;

    const Value& Get(const Location& loc) const;
    void Set(const Location& loc, Value value);

    void PushPendingCall(std::size_t return_pc, std::size_t expected_args);
    void BeginFrame(std::size_t args_count, std::vector<Value> args,
                    std::size_t locals_count, std::size_t stack_base);
    bool HasActiveFrame() const;
    CallFrame PopFrame();

private:
    std::unordered_map<std::string, Value> globals_;
    std::vector<CallFrame> frames_;
};

} // namespace sil::vm
