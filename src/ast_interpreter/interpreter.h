#pragma once

#include <memory>
#include <string_view>

#include "bin_op_executor/bin_op_executor.h"
#include "calls_stack/calls_stack.h"
#include "input_provider.h"
#include "output_provider.h"

class Const;
class Var;
class ElemAccess;
class Length;
class BinOpExpr;
class ListExpr;
class SexpExpr;
class CallExpr;

class SkipStmt;
class SeqStmt;
class AssignStmt;
class AssignElemStmt;
class ReadStmt;
class WriteStmt;
class WhileStmt;
class DoWhileStmt;
class IfStmt;
class SwitchStmt;
class ScopeStmt;
class VarDecl;
class FunDecl;
class ReturnStmt;
class CallStmt;
class ArrayPattern;
class BindPattern;
class IntPattern;
class SexpPattern;
class StringPattern;
class WildcardPattern;

namespace sil::ast_interp {

class Interpreter {
public:
    Interpreter(std::unique_ptr<InputProvider> input_provider,
                std::unique_ptr<OutputProvider> output_provider);

    Value Visit(const Var& node);
    Value Visit(const ElemAccess& node);
    Value Visit(const Length& node);
    Value Visit(const Const& node);
    Value Visit(const BinOpExpr& node);
    Value Visit(const ListExpr& node);
    Value Visit(const SexpExpr& node);
    Value Visit(const CallExpr& node);

    void Visit(const SkipStmt& node);
    void Visit(const SeqStmt& node);
    void Visit(const AssignStmt& node);
    void Visit(const AssignElemStmt& node);
    void Visit(const ReadStmt& node);
    void Visit(const WriteStmt& node);
    void Visit(const WhileStmt& node);
    void Visit(const DoWhileStmt& node);
    void Visit(const IfStmt& node);
    void Visit(const SwitchStmt& node);
    void Visit(const ScopeStmt& node);
    void Visit(const VarDecl& node);
    void Visit(const FunDecl& node);
    void Visit(const ReturnStmt& node);
    void Visit(const CallStmt& node);

    bool Visit(const ArrayPattern& node, const Value& value);
    bool Visit(const BindPattern& node, const Value& value);
    bool Visit(const IntPattern& node, const Value& value);
    bool Visit(const SexpPattern& node, const Value& value);
    bool Visit(const StringPattern& node, const Value& value);
    bool Visit(const WildcardPattern, const Value& value);
private:
    CallsStack calls_stack_;
    std::unique_ptr<InputProvider> input_provider_;
    std::unique_ptr<OutputProvider> output_provider_;
    BinOpExecutor bin_op_executor_;

    void print_impl(const Value& to_print);
    std::pair<Value, std::string_view> parse_impl(std::string_view input);
    std::pair<Value, std::string_view> parse_array(std::string_view input);
    std::pair<Value, std::string_view> parse_sexp_simple(std::string_view input);
    std::pair<Value, std::string_view> parse_sexp(std::string_view input);
    std::pair<Value, std::string_view> parse_num(std::string_view input);
    std::pair<Value, std::string_view> parse_string(std::string_view input);
    std::pair<Value, std::string_view> parse_char(std::string_view input);
    std::pair<List, std::string_view> parse_values(std::string_view input, char stop);
    std::string_view trim(std::string_view input);
};

} // namespace sil::ast_interp
