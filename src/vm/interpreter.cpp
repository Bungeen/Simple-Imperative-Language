#include "interpreter.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <stack>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "calls_stack/calls_stack.h"
#include "command.h"
#include "value.h"
#include "value_io.h"

namespace sil::vm {

Interpreter::Interpreter(std::unique_ptr<InputProvider> input_provider,
                         std::unique_ptr<OutputProvider> output_provider) 
    : input_provider_(std::move(input_provider))
    , output_provider_(std::move(output_provider))
    , bin_op_executor_()
{}

void Interpreter::interpret(std::vector<Command> program) {
    std::unordered_map<std::string, std::size_t> labels;

    for (std::size_t i = 0; i < program.size(); i++) {
        if (program[i].operation == Operation::Label)
            labels[std::get<std::string>(program[i].argument)] = i;
    }

    std::stack<Value, std::vector<Value>> stack;
    CallsStack state;

    auto require_stack = [&stack](std::size_t n, const char* op) {
        if (stack.size() < n) {
            throw std::logic_error(std::string("stack underflow in ") + op);
        }
    };

    auto find_label = [&labels](const std::string& name) -> std::size_t {
        auto it = labels.find(name);
        if (it == labels.end()) {
            throw std::logic_error("unknown label: " + name);
        }
        return it->second;
    };

    std::size_t pointer = 0;

    while (pointer < program.size()) {
        switch (program[pointer].operation) {
            case Operation::Read: {
                stack.push(sil::parse_input(input_provider_->get_input()));
                break;
            }
            case Operation::Write: {
                require_stack(1, "WRITE");
                sil::print_value(stack.top(), *output_provider_);
                stack.pop();
                break;
            }
            case Operation::Ld:
                stack.push(state.Get(std::get<Location>(program[pointer].argument)));
                break;
            case Operation::St: {
                require_stack(1, "ST");
                state.Set(std::get<Location>(program[pointer].argument), stack.top());
                stack.pop();
                break;
            }
            case Operation::Const:
                stack.push(std::get<std::int64_t>(program[pointer].argument));
                break;
            case Operation::String:
                stack.push(std::make_shared<std::string>(std::get<std::string>(program[pointer].argument)));
                break;
            case Operation::Array: {
                std::int64_t count = std::get<std::int64_t>(program[pointer].argument);
                if (count < 0) {
                    throw std::logic_error("negative array size");
                }
                require_stack(static_cast<std::size_t>(count), "ARRAY");
                auto list = std::make_shared<List>(static_cast<std::size_t>(count));
                for (std::int64_t i = count - 1; i >= 0; --i) {
                    (*list)[static_cast<std::size_t>(i)] = std::move(stack.top());
                    stack.pop();
                }
                stack.push(list);
                break;
            }
            case Operation::Sexp: {
                const auto& arg = std::get<SexpArg>(program[pointer].argument);
                if (arg.count < 0) {
                    throw std::logic_error("negative sexp argument count");
                }
                require_stack(static_cast<std::size_t>(arg.count), "SEXP");
                auto sexp = std::make_shared<Sexp>();
                sexp->tag = arg.tag;
                sexp->values.resize(static_cast<std::size_t>(arg.count));
                for (std::int64_t i = arg.count - 1; i >= 0; --i) {
                    sexp->values[static_cast<std::size_t>(i)] = std::move(stack.top());
                    stack.pop();
                }
                stack.push(sexp);
                break;
            }
            case Operation::Length: {
                require_stack(1, "LENGTH");
                Value val = stack.top();
                stack.pop();
                auto length_op = Overload{
                    [](auto arg) -> std::int64_t {
                        throw std::logic_error("Invalid type for length");
                    },
                    [](const std::shared_ptr<List>& list) -> std::int64_t {
                        return static_cast<std::int64_t>(list->size());
                    },
                    [](const std::shared_ptr<Sexp>& sexp) -> std::int64_t {
                        return static_cast<std::int64_t>(sexp->values.size());
                    },
                    [](const std::shared_ptr<std::string>& str) -> std::int64_t {
                        return static_cast<std::int64_t>(str->size());
                    }
                };
                stack.push(std::visit(length_op, val));
                break;
            }
            case Operation::Elem: {
                require_stack(2, "ELEM");
                Value idx_val = stack.top();
                stack.pop();
                Value list_val = stack.top();
                stack.pop();

                auto elem_op = Overload{
                    [](auto arg1, auto arg2) -> Value {
                        throw std::logic_error("Invalid types for element access");
                    },
                    [](const std::shared_ptr<List>& list, std::int64_t pos) -> Value {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(list->size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= list->size())
                            throw std::out_of_range("list index out of range");
                        return (*list)[static_cast<std::size_t>(pos)];
                    },
                    [](const std::shared_ptr<Sexp>& sexp, std::int64_t pos) -> Value {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(sexp->values.size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= sexp->values.size())
                            throw std::out_of_range("sexp index out of range");
                        return sexp->values[static_cast<std::size_t>(pos)];
                    },
                    [](const std::shared_ptr<std::string>& str, std::int64_t pos) -> Value {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(str->size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= str->size())
                            throw std::out_of_range("string index out of range");
                        return static_cast<std::int64_t>(static_cast<unsigned char>((*str)[static_cast<std::size_t>(pos)]));
                    }
                };
                stack.push(std::visit(elem_op, list_val, idx_val));
                break;
            }
            case Operation::Set: {
                require_stack(3, "SET");
                Value val = stack.top();
                stack.pop();
                Value idx_val = stack.top();
                stack.pop();
                Value list_val = stack.top();
                stack.pop();

                auto set_op = Overload{
                    [](auto arg1, auto arg2, auto arg3) {
                        throw std::logic_error("Invalid types for element assignment");
                    },
                    [](const std::shared_ptr<List>& list, std::int64_t pos, const auto& v) {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(list->size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= list->size())
                            throw std::out_of_range("list index out of range");
                        (*list)[static_cast<std::size_t>(pos)] = Value(v);
                    },
                    [](const std::shared_ptr<Sexp>& sexp, std::int64_t pos, const auto& v) {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(sexp->values.size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= sexp->values.size())
                            throw std::out_of_range("sexp index out of range");
                        sexp->values[static_cast<std::size_t>(pos)] = Value(v);
                    },
                    [](const std::shared_ptr<std::string>& str, std::int64_t pos, std::int64_t char_code) {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(str->size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= str->size())
                            throw std::out_of_range("string index out of range");
                        if (char_code > std::numeric_limits<char>::max() || char_code < std::numeric_limits<char>::min())
                            throw std::out_of_range("can not assign to char integer not from char limits");
                        (*str)[static_cast<std::size_t>(pos)] = static_cast<char>(char_code);
                    },
                    [](const std::shared_ptr<std::string>& str, std::int64_t pos, const std::shared_ptr<std::string>& s) {
                        if (pos < 0)
                            pos = static_cast<std::int64_t>(str->size()) + pos;
                        if (pos < 0 || static_cast<std::size_t>(pos) >= str->size())
                            throw std::out_of_range("string index out of range");
                        if (s->size() != 1)
                            throw std::logic_error("expected 1-char string");
                        (*str)[static_cast<std::size_t>(pos)] = (*s)[0];
                    }
                };
                std::visit(set_op, list_val, idx_val, val);
                break;
            }
            case Operation::Binop: {
                require_stack(2, "BINOP");
                Value rhs = stack.top();
                stack.pop();
                Value lhs = stack.top();
                stack.pop();
                BinOp operation = std::get<BinOp>(program[pointer].argument);
                stack.push(bin_op_executor_.ExecuteBinOp(operation, lhs, rhs));
                break;
            }
            case Operation::Label:
                break;
            case Operation::Jmp:
                pointer = find_label(std::get<std::string>(program[pointer].argument));
                break;
            case Operation::Jz:
                require_stack(1, "JZ");
                if (!stack.top().to_bool())
                    pointer = find_label(std::get<std::string>(program[pointer].argument));
                stack.pop();
                break;
            case Operation::Jnz:
                require_stack(1, "JNZ");
                if (stack.top().to_bool())
                    pointer = find_label(std::get<std::string>(program[pointer].argument));
                stack.pop();
                break;
            case Operation::Patt: {
                require_stack(1, "PATT");
                Value value = stack.top();
                stack.pop();

                CommandArgument arg = program[pointer].argument;

                auto matching = Overload(
                    [](auto arg1, auto arg2)->std::int64_t {
                        throw std::logic_error("Invalid types for pattern matching");
                    },
                    [](const std::shared_ptr<Sexp>& sexp, const SexpArg& pattern)->std::int64_t {
                        return (sexp->tag == pattern.tag) && (sexp->values.size() == pattern.count);
                    },
                    [](const auto&, const SexpArg&)->std::int64_t {
                        return 0;
                    },
                    [](const std::shared_ptr<Sexp>& sexp, const std::string& pattern)->std::int64_t {
                        return pattern == "#sexp";
                    },
                    [](const std::shared_ptr<List>& list, const std::string& pattern)->std::int64_t {
                        return pattern == "#array";
                    },
                    [](const std::shared_ptr<std::string>& str, const std::string& pattern)->std::int64_t {
                        return pattern == "#string";
                    },
                    [](std::int64_t number, const std::string& pattern)->std::int64_t {
                        return pattern == "#int";
                    },
                    [](const FunRef&, const std::string&)->std::int64_t {
                        return 0;
                    },
                    [](const std::shared_ptr<sil::ast_interp::FunctionDef>&, const std::string&)->std::int64_t {
                        return 0;
                    }
                );

                stack.push(std::visit(matching, value, arg));
                break;
            }
            case Operation::Dup:
                require_stack(1, "DUP");
                stack.push(stack.top());
                break;
            case Operation::Drop:
                require_stack(1, "DROP");
                stack.pop();
                break;
            case Operation::Begin: {
                const auto& arg = std::get<BeginArg>(program[pointer].argument);
                if (stack.size() < arg.args_count) {
                    throw std::logic_error("stack underflow in BEGIN");
                }
                std::vector<Value> args(arg.args_count);
                for (std::size_t i = arg.args_count; i > 0; --i) {
                    args[i - 1] = std::move(stack.top());
                    stack.pop();
                }
                state.BeginFrame(arg.args_count, std::move(args), arg.locals_count, stack.size());
                break;
            }
            case Operation::Call: {
                const auto& arg = std::get<CallArg>(program[pointer].argument);
                auto it = labels.find(arg.label);
                if (it == labels.end()) {
                    throw std::logic_error("unknown function label: " + arg.label);
                }
                state.PushPendingCall(pointer, arg.args_count);
                pointer = it->second;
                break;
            }
            case Operation::Func: {
                stack.push(std::get<FunRef>(program[pointer].argument));
                break;
            }
            case Operation::CallInd: {
                const auto args_count = static_cast<std::size_t>(std::get<std::int64_t>(program[pointer].argument));
                if (stack.empty()) {
                    throw std::logic_error("stack underflow in CALLIND");
                }
                Value callee = std::move(stack.top());
                stack.pop();
                const auto* fun_ref = std::get_if<FunRef>(&callee);
                if (!fun_ref) {
                    throw std::logic_error("value is not callable");
                }
                if (fun_ref->args_count != args_count) {
                    throw std::logic_error("argument count mismatch in indirect function call");
                }
                auto it = labels.find(fun_ref->label);
                if (it == labels.end()) {
                    throw std::logic_error("unknown function label: " + fun_ref->label);
                }
                state.PushPendingCall(pointer, args_count);
                pointer = it->second;
                break;
            }
            case Operation::MatchFail:
                throw std::logic_error("no match found");
            case Operation::End: {
                if (!state.HasActiveFrame()) {
                    return;
                }
                CallFrame frame = state.PopFrame();
                if (!frame.has_return_pc) {
                    while (stack.size() > frame.stack_base) {
                        stack.pop();
                    }
                    return;
                }
                Value ret_val = static_cast<std::int64_t>(0);
                if (stack.size() > frame.stack_base) {
                    ret_val = std::move(stack.top());
                    stack.pop();
                }
                while (stack.size() > frame.stack_base) {
                    stack.pop();
                }
                stack.push(std::move(ret_val));
                pointer = frame.return_pc;
                break;
            }
            default:
                throw std::logic_error("unexpected command");
        }

        pointer++;
    }
}

} // namespace sil::vm
