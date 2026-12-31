#include "interpreter.h"

#include <limits>
#include <memory>
#include <stdexcept>

#include "ast.h"
#include "value_io.h"

namespace sil::ast_interp {

Interpreter::Interpreter(std::unique_ptr<InputProvider> input_provider,
                         std::unique_ptr<OutputProvider> output_provider)
    : calls_stack_()
    , input_provider_(std::move(input_provider))
    , output_provider_(std::move(output_provider))
    , bin_op_executor_()
{}

Value Interpreter::Visit(const Var& node) {
    return calls_stack_.Get(node.get_var_name());
}

Value Interpreter::Visit(const ElemAccess& node) {
    const Value& list = node.get_list().evaluate(*this);
    const Value& selector = node.get_selector().evaluate(*this);

    auto value_access = Overload{
        [](auto arg1, auto arg2)->Value {
            throw std::logic_error("Invalid types for element access");
        },
        [](const std::shared_ptr<List>& list, std::int64_t pos)->Value {
            if (pos < 0)
                pos = list->size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= list->size())
                throw std::out_of_range("list index out of range");
            return list->at(static_cast<size_t>(pos));
        },
        [](const std::shared_ptr<Sexp>& sexp, std::int64_t pos)->Value {
            if (pos < 0)
                pos = sexp->values.size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= sexp->values.size())
                throw std::out_of_range("list index out of range");
            return sexp->values.at(static_cast<size_t>(pos));
        },
        [](const std::shared_ptr<std::string>& str, std::int64_t pos)->Value {
            if (pos < 0)
                pos = str->size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= str->size())
                throw std::out_of_range("string index out of range");
            return static_cast<std::int64_t>(static_cast<unsigned char>(str->at(static_cast<size_t>(pos))));
        }
    };

    return std::visit(value_access, list, selector);
}

Value Interpreter::Visit(const Length& node) {
    const Value& list = node.get_list().evaluate(*this);

    auto length_access = Overload{
        [](auto arg1)->Value {
            throw std::logic_error("Invalid types for length");
        },
        [](const std::shared_ptr<List>& list)->Value {
            return static_cast<std::int64_t>(list->size());
        },
        [](const std::shared_ptr<Sexp>& sexp)->Value {
            return static_cast<std::int64_t>(sexp->values.size());
        },
        [](const std::shared_ptr<std::string>& str)->Value {
            return static_cast<std::int64_t>(str->size());
        }
    };

    return std::visit(length_access, list);
}

Value Interpreter::Visit(const Const& node) {
    return node.get_value();
}

Value Interpreter::Visit(const ListExpr& node) {
    const std::vector<ExprPtr>& params = node.get_params();

    std::shared_ptr<List> result = std::make_shared<List>();

    for (const auto& param : params) {
        result->push_back(param->evaluate(*this));
    }

    return result;
}

Value Interpreter::Visit(const SexpExpr& node) {
    const std::vector<ExprPtr>& params = node.get_params();
    const std::string& tag = node.get_tag();

    List result{};

    for (const auto& param : params) {
        result.push_back(param->evaluate(*this));
    }

    return std::make_shared<Sexp>(tag, result);
}

Value Interpreter::Visit(const BinOpExpr& node) {
    const Value& lhs = node.get_lhs().evaluate(*this);
    const Value& rhs = node.get_rhs().evaluate(*this);

    return bin_op_executor_.ExecuteBinOp(node.get_operation(), lhs, rhs);
}

void Interpreter::Visit(const SkipStmt& node) {
    return;
}

void Interpreter::Visit(const SeqStmt& node) {
    node.get_lhs().execute(*this);
    node.get_rhs().execute(*this);
}

void Interpreter::Visit(const AssignStmt& node) {
    
    const Value& src = node.get_src().evaluate(*this);

    calls_stack_.SetValueForFunction(node.get_dst_name(), src);
}

void Interpreter::Visit(const AssignElemStmt& node) {
    
    const Value& src = node.get_src().evaluate(*this);
    const Value& dst = node.get_dst().evaluate(*this);
    const Value& idx = node.get_idx().evaluate(*this);
    
    auto assign = Overload{
        [](auto arg1, auto arg2, auto arg3) {
            throw std::logic_error("Invalid types for element assignment");
        },
        [](const std::shared_ptr<List>& list, std::int64_t pos, auto value) {
            if (pos < 0)
                pos = list->size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= list->size())
                throw std::out_of_range("list index out of range");

            list->at(pos) = value;
        },
        [](const std::shared_ptr<std::string>& str, std::int64_t pos, std::int64_t value) {
            if (pos < 0)
                pos = str->size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= str->size())
                throw std::out_of_range("string index out of range");
            if ((value > std::numeric_limits<char>::max()) || (value < std::numeric_limits<char>::min()))
                throw std::out_of_range("can not assign to char integer not from char limits");

            str->at(pos) = static_cast<char>(value);
        },
        [](const std::shared_ptr<std::string>& str, std::int64_t pos, const std::shared_ptr<std::string>& value) {
            if (pos < 0)
                pos = str->size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= str->size())
                throw std::out_of_range("string index out of range");
            if (value->size() != 1)
                throw std::logic_error("expected 1-char string");

            str->at(pos) = (*value)[0];
        },
        [](const std::shared_ptr<Sexp>& sexp, std::int64_t pos, auto value) {
            if (pos < 0)
                pos = sexp->values.size() + pos;
            if (pos < 0 || static_cast<size_t>(pos) >= sexp->values.size())
                throw std::out_of_range("string index out of range");

            sexp->values.at(pos) = value;
        }
    };

    std::visit(assign, dst, idx, src);
}

void Interpreter::Visit(const ReadStmt& node) {
    Value value = sil::parse_input(input_provider_->get_input());
    calls_stack_.SetValueForFunction(node.get_variable_name(), std::move(value));
}

void Interpreter::Visit(const WriteStmt& node) {
    const Value& to_print = node.get_value().evaluate(*this);
    sil::print_value(to_print, *output_provider_);
}

void Interpreter::Visit(const WhileStmt& node) {
    while (node.get_condition().evaluate(*this).to_bool()) {
        node.get_body().execute(*this);
    }
}

void Interpreter::Visit(const DoWhileStmt& node) {
    do {
        node.get_body().execute(*this);
    } while (node.get_condition().evaluate(*this).to_bool());
}

void Interpreter::Visit(const IfStmt& node) {
    if (node.get_condition().evaluate(*this).to_bool()) {
        node.get_then_branch().execute(*this);
    }
    else {
        node.get_else_branch().execute(*this);
    }
}

void Interpreter::Visit(const SwitchStmt& node) {
    const Value& value = node.get_value().evaluate(*this);
    calls_stack_.AddScope();
    try {
        for (auto& [pattern, branch] : node.get_cases()) {
            if (pattern->check(*this, value)) {
                branch->execute(*this);
                calls_stack_.RemoveScope();
                return;
            }
        }
        throw std::logic_error("no match found");
    } catch (...) {
        calls_stack_.RemoveScope();
        throw;
    }
}

bool Interpreter::Visit(const ArrayPattern& node, const Value& value) {
    const std::vector<PatternPtr>& patterns = node.get_patterns();

    auto check_patterns = Overload{
        [](auto arg1)->bool {
            return false;
        },
        [&](const std::shared_ptr<List>& list)->bool {
            if (patterns.size() != list->size())
                return false;

            for (std::size_t i = 0; i < patterns.size(); ++i) {
                if (!patterns[i]->check(*this, list->at(i)))
                    return false;
            }

            return true;
        }
    };

    return std::visit(check_patterns, value);
}

bool Interpreter::Visit(const BindPattern& node, const Value& value) {
    const std::string& target = node.get_var_name();

    if (!node.get_pattern().check(*this, value))
        return false;

    calls_stack_.SetValueForScope(target, value);

    return true;
}

bool Interpreter::Visit(const IntPattern& node, const Value& value) {
    const std::int64_t& target = node.get_value();

    auto check_string = Overload{
        [](auto arg1)->bool {
            return false;
        },
        [&target](const std::int64_t& value)->bool {
            return target == value;
        }
    };

    return std::visit(check_string, value);
}

bool Interpreter::Visit(const SexpPattern& node, const Value& value) {
    const std::string& tag = node.get_tag();
    const std::vector<PatternPtr>& patterns = node.get_patterns();

    auto check_sexp = Overload{
        [](auto arg1)->bool {
            return false;
        },
        [&](const std::shared_ptr<Sexp>& sexp)->bool {
            if ((tag != sexp->tag) || (patterns.size() != sexp->values.size()))
                return false;

            for (std::size_t i = 0; i < patterns.size(); ++i) {
                if (!patterns[i]->check(*this, sexp->values[i]))
                    return false;
            }

            return true;
        }
    };

    return std::visit(check_sexp, value);
}

bool Interpreter::Visit(const StringPattern& node, const Value& value) {
    const std::string& target = node.get_value();

    auto check_string = Overload{
        [](auto arg1)->bool {
            return false;
        },
        [&target](const std::shared_ptr<std::string>& value)->bool {
            if (!target.empty() && target[0] == '#') {
                if (target != "#string")
                    return false;

                return true;
            }

            return target == *value;
        },
        [&target](const std::shared_ptr<List>& value)->bool {
            return target == "#array";
        },
        [&target](const std::shared_ptr<Sexp>& value)->bool {
            return target == "#sexp";
        },
        [&target](const std::int64_t& value)->bool {
            return target == "#int";
        }
    };

    return std::visit(check_string, value);
}

bool Interpreter::Visit(const WildcardPattern, const Value& value) {
    return true;
}

namespace {
struct ReturnException {
    Value value;
};
}

Value Interpreter::Visit(const CallExpr& node) {
    const auto& args = node.get_args();
    std::vector<Value> arg_values;
    arg_values.reserve(args.size());
    for (const auto& arg : args) {
        arg_values.push_back(arg->evaluate(*this));
    }

    const Value& callee = calls_stack_.Get(node.get_name());
    const auto* func_ptr = std::get_if<std::shared_ptr<FunctionDef>>(&callee);
    if (!func_ptr || !*func_ptr) {
        throw std::logic_error("value is not callable: " + node.get_name());
    }
    const FunctionDef& func = **func_ptr;
    if (func.params.size() != arg_values.size()) {
        throw std::logic_error("Argument count mismatch in function call: " + node.get_name());
    }

    calls_stack_.AddFunction();
    for (std::size_t i = 0; i < func.params.size(); ++i) {
        calls_stack_.SetValueForScope(func.params[i], std::move(arg_values[i]));
    }

    try {
        func.body->execute(*this);
        calls_stack_.RemoveFunction();
        return static_cast<std::int64_t>(0);
    } catch (const ReturnException& ret) {
        calls_stack_.RemoveFunction();
        return ret.value;
    } catch (...) {
        calls_stack_.RemoveFunction();
        throw;
    }
}

void Interpreter::Visit(const CallStmt& node) {
    const auto& args = node.get_args();
    std::vector<Value> arg_values;
    arg_values.reserve(args.size());
    for (const auto& arg : args) {
        arg_values.push_back(arg->evaluate(*this));
    }

    const Value& callee = calls_stack_.Get(node.get_name());
    const auto* func_ptr = std::get_if<std::shared_ptr<FunctionDef>>(&callee);
    if (!func_ptr || !*func_ptr) {
        throw std::logic_error("value is not callable: " + node.get_name());
    }
    const FunctionDef& func = **func_ptr;
    if (func.params.size() != arg_values.size()) {
        throw std::logic_error("Argument count mismatch in function call: " + node.get_name());
    }

    calls_stack_.AddFunction();
    for (std::size_t i = 0; i < func.params.size(); ++i) {
        calls_stack_.SetValueForScope(func.params[i], std::move(arg_values[i]));
    }

    try {
        func.body->execute(*this);
        calls_stack_.RemoveFunction();
    } catch (const ReturnException&) {
        calls_stack_.RemoveFunction();
    } catch (...) {
        calls_stack_.RemoveFunction();
        throw;
    }
}

void Interpreter::Visit(const ScopeStmt& node) {
    calls_stack_.AddScope();
    try {
        for (const auto& decl : node.get_decls()) {
            decl->execute(*this);
        }
        node.get_body().execute(*this);
        calls_stack_.RemoveScope();
    } catch (...) {
        calls_stack_.RemoveScope();
        throw;
    }
}

void Interpreter::Visit(const VarDecl& node) {
    Value val = node.has_init() ? node.get_init().evaluate(*this) : Value(static_cast<std::int64_t>(0));
    calls_stack_.SetValueForScope(node.get_name(), std::move(val));
}

void Interpreter::Visit(const FunDecl& node) {
    calls_stack_.SetValueForScope(
        node.get_name(),
        std::make_shared<FunctionDef>(FunctionDef{
            node.get_name(),
            node.get_params(),
            node.get_body_ptr()
        })
    );
}

void Interpreter::Visit(const ReturnStmt& node) {
    Value val = node.has_expr() ? node.get_expr().evaluate(*this) : Value(static_cast<std::int64_t>(0));
    throw ReturnException{std::move(val)};
}

} // namespace sil::ast_interp
