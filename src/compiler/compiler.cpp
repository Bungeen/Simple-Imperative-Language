#include "compiler.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "ast.h"

namespace {

struct FuncInfo {
    std::string label;
    std::size_t params_count = 0;
};

struct BlockScope {
    std::unordered_map<std::string, Location> vars;
    std::unordered_map<std::string, FuncInfo> funcs;
    std::size_t local_slot_base = 0;
};

struct FunctionContext {
    bool is_main = false;
    std::unordered_map<std::string, std::size_t> params;
    std::vector<BlockScope> blocks;
    std::size_t current_local_slot = 0;
    std::size_t max_locals = 0;
};

struct CompilerContext {
    std::size_t next_label = 0;
    std::size_t next_global_suffix = 0;
    std::unordered_set<std::string> used_globals;
    std::vector<FunctionContext> functions;
    std::vector<std::vector<Command>> compiled_functions;

    std::string make_label(const std::string& prefix = "L") {
        return prefix + "_" + std::to_string(next_label++);
    }

    FunctionContext& current_fn() {
        return functions.back();
    }

    const FunctionContext& current_fn() const {
        return functions.back();
    }

    void push_block() {
        BlockScope scope;
        scope.local_slot_base = current_fn().current_local_slot;
        current_fn().blocks.push_back(std::move(scope));
    }

    void pop_block() {
        current_fn().current_local_slot = current_fn().blocks.back().local_slot_base;
        current_fn().blocks.pop_back();
    }

    Location alloc_local(const std::string& name) {
        FunctionContext& fn = current_fn();
        std::size_t slot = fn.current_local_slot++;
        fn.max_locals = std::max(fn.max_locals, fn.current_local_slot);
        Location loc = LocalLoc{slot};
        fn.blocks.back().vars[name] = loc;
        return loc;
    }

    Location declare_var(const std::string& name) {
        FunctionContext& fn = current_fn();
        if (!fn.is_main) {
            return alloc_local(name);
        }

        std::string glob_name = used_globals.contains(name)
            ? name + "#" + std::to_string(next_global_suffix++)
            : name;
        used_globals.insert(glob_name);
        Location loc = GlobLoc{std::move(glob_name)};
        fn.blocks.back().vars[name] = loc;
        return loc;
    }

    Location resolve_var(const std::string& name) {
        const FunctionContext& fn = current_fn();

        for (auto it = fn.blocks.rbegin(); it != fn.blocks.rend(); ++it) {
            if (auto found = it->vars.find(name); found != it->vars.end()) {
                return found->second;
            }
        }

        if (!fn.is_main) {
            if (auto param_it = fn.params.find(name); param_it != fn.params.end()) {
                return ArgLoc{param_it->second};
            }

            for (std::size_t i = functions.size() - 1; i > 1; --i) {
                const FunctionContext& outer = functions[i - 1];
                if (outer.params.contains(name)) {
                    throw std::invalid_argument("cannot access parameter of enclosing function: " + name);
                }
                for (const auto& block : outer.blocks) {
                    if (block.vars.contains(name)) {
                        throw std::invalid_argument("cannot access local variable of enclosing function: " + name);
                    }
                }
            }
        }

        const FunctionContext& main_fn = functions.front();
        for (auto it = main_fn.blocks.rbegin(); it != main_fn.blocks.rend(); ++it) {
            if (auto found = it->vars.find(name); found != it->vars.end()) {
                if (!fn.is_main && std::holds_alternative<LocalLoc>(found->second)) {
                    throw std::invalid_argument("cannot access local variable of enclosing function: " + name);
                }
                return found->second;
            }
        }

        used_globals.insert(name);
        return GlobLoc{name};
    }

    std::optional<FuncInfo> try_resolve_func(const std::string& name) const {
        for (auto fn_it = functions.rbegin(); fn_it != functions.rend(); ++fn_it) {
            for (auto blk_it = fn_it->blocks.rbegin(); blk_it != fn_it->blocks.rend(); ++blk_it) {
                if (auto found = blk_it->funcs.find(name); found != blk_it->funcs.end()) {
                    return found->second;
                }
            }
        }
        return std::nullopt;
    }

    std::optional<Location> try_resolve_callable_var(const std::string& name) const {
        const FunctionContext& fn = current_fn();
        for (auto it = fn.blocks.rbegin(); it != fn.blocks.rend(); ++it) {
            if (auto found = it->vars.find(name); found != it->vars.end()) {
                return found->second;
            }
        }
        if (!fn.is_main) {
            if (auto param_it = fn.params.find(name); param_it != fn.params.end()) {
                return ArgLoc{param_it->second};
            }
            for (std::size_t i = functions.size() - 1; i > 1; --i) {
                const FunctionContext& outer = functions[i - 1];
                if (outer.params.contains(name)) {
                    return std::nullopt;
                }
                for (const auto& block : outer.blocks) {
                    if (block.vars.contains(name)) {
                        return std::nullopt;
                    }
                }
            }
            const FunctionContext& main_fn = functions.front();
            for (auto it = main_fn.blocks.rbegin(); it != main_fn.blocks.rend(); ++it) {
                if (auto found = it->vars.find(name); found != it->vars.end()) {
                    if (std::holds_alternative<GlobLoc>(found->second)) {
                        return found->second;
                    }
                    return std::nullopt;
                }
            }
        }
        return std::nullopt;
    }
};

void compile_expr(const Expr& expr, std::vector<Command>& commands, CompilerContext& ctx);
void compile_stmt(const Stmt& stmt, std::vector<Command>& commands, CompilerContext& ctx);

void compile_call(const std::string& name, const std::vector<ExprPtr>& args,
                  std::vector<Command>& commands, CompilerContext& ctx) {
    for (const auto& arg : args) {
        compile_expr(*arg, commands, ctx);
    }

    const std::size_t arg_count = args.size();
    if (auto var_loc = ctx.try_resolve_callable_var(name)) {
        commands.push_back(Command{Operation::Ld, *var_loc});
        commands.push_back(Command{Operation::CallInd, static_cast<std::int64_t>(arg_count)});
        return;
    }

    if (auto func = ctx.try_resolve_func(name)) {
        if (arg_count != func->params_count) {
            throw std::invalid_argument("argument count mismatch in call to " + name);
        }
        commands.push_back(Command{Operation::Call, CallArg{func->label, arg_count}});
        return;
    }

    Location loc = ctx.resolve_var(name);
    commands.push_back(Command{Operation::Ld, loc});
    commands.push_back(Command{Operation::CallInd, static_cast<std::int64_t>(arg_count)});
}

void compile_expr(const Expr& expr, std::vector<Command>& commands, CompilerContext& ctx) {
    if (const auto* node = dynamic_cast<const Const*>(&expr)) {
        std::visit(Overload{
            [](const auto&) {
                throw std::invalid_argument("unsupported constant type");
            },
            [&commands](std::int64_t num) {
                commands.push_back(Command{Operation::Const, num});
            },
            [&commands](const std::shared_ptr<std::string>& str) {
                commands.push_back(Command{Operation::String, *str});
            }
        }, node->get_value());
        return;
    }

    if (const auto* node = dynamic_cast<const Var*>(&expr)) {
        commands.push_back(Command{Operation::Ld, ctx.resolve_var(node->get_var_name())});
        return;
    }

    if (const auto* node = dynamic_cast<const BinOpExpr*>(&expr)) {
        compile_expr(node->get_lhs(), commands, ctx);
        compile_expr(node->get_rhs(), commands, ctx);
        commands.push_back(Command{Operation::Binop, node->get_operation()});
        return;
    }

    if (const auto* node = dynamic_cast<const Length*>(&expr)) {
        compile_expr(node->get_list(), commands, ctx);
        commands.push_back(Command{Operation::Length});
        return;
    }

    if (const auto* node = dynamic_cast<const ElemAccess*>(&expr)) {
        compile_expr(node->get_list(), commands, ctx);
        compile_expr(node->get_selector(), commands, ctx);
        commands.push_back(Command{Operation::Elem});
        return;
    }

    if (const auto* node = dynamic_cast<const ListExpr*>(&expr)) {
        const auto& params = node->get_params();
        for (const auto& elem : params) {
            compile_expr(*elem, commands, ctx);
        }
        commands.push_back(Command{Operation::Array, static_cast<std::int64_t>(params.size())});
        return;
    }

    if (const auto* node = dynamic_cast<const SexpExpr*>(&expr)) {
        const auto& params = node->get_params();
        for (const auto& elem : params) {
            compile_expr(*elem, commands, ctx);
        }
        commands.push_back(Command{Operation::Sexp, SexpArg{node->get_tag(), static_cast<std::int64_t>(params.size())}});
        return;
    }

    if (const auto* node = dynamic_cast<const CallExpr*>(&expr)) {
        compile_call(node->get_name(), node->get_args(), commands, ctx);
        return;
    }

    throw std::invalid_argument("unknown expression node");
}

void compile_path(const std::vector<std::size_t>& path, std::vector<Command>& commands) {
    commands.push_back(Command{Operation::Dup});
    for (std::size_t pos : path) {
        commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(pos)});
        commands.push_back(Command{Operation::Elem});
    }
}

void compile_pattern(const Pattern& pattern, std::vector<std::size_t>& value_path,
                     const std::string& fail_label, std::vector<Command>& commands,
                     CompilerContext& ctx) {
    if (const auto* node = dynamic_cast<const IntPattern*>(&pattern)) {
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, std::string("#int")});
        commands.push_back(Command{Operation::Jz, fail_label});
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Const, node->get_value()});
        commands.push_back(Command{Operation::Binop, BinOp::Equal});
        commands.push_back(Command{Operation::Jz, fail_label});
        return;
    }

    if (const auto* node = dynamic_cast<const StringPattern*>(&pattern)) {
        const std::string& text = node->get_value();
        compile_path(value_path, commands);
        if (!text.empty() && text.front() == '#') {
            commands.push_back(Command{Operation::Patt, text});
        } else {
            commands.push_back(Command{Operation::Patt, std::string("#string")});
            commands.push_back(Command{Operation::Jz, fail_label});
            compile_path(value_path, commands);
            commands.push_back(Command{Operation::String, text});
            commands.push_back(Command{Operation::Binop, BinOp::Equal});
        }
        commands.push_back(Command{Operation::Jz, fail_label});
        return;
    }

    if (dynamic_cast<const WildcardPattern*>(&pattern) != nullptr) {
        return;
    }

    if (const auto* node = dynamic_cast<const BindPattern*>(&pattern)) {
        compile_pattern(node->get_pattern(), value_path, fail_label, commands, ctx);
        Location loc = ctx.declare_var(node->get_var_name());
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::St, loc});
        return;
    }

    if (const auto* node = dynamic_cast<const ArrayPattern*>(&pattern)) {
        const auto& elems = node->get_patterns();
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, std::string("#array")});
        commands.push_back(Command{Operation::Jz, fail_label});
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Length});
        commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(elems.size())});
        commands.push_back(Command{Operation::Binop, BinOp::Equal});
        commands.push_back(Command{Operation::Jz, fail_label});

        for (std::size_t i = 0; i < elems.size(); ++i) {
            value_path.push_back(i);
            compile_pattern(*elems[i], value_path, fail_label, commands, ctx);
            value_path.pop_back();
        }
        return;
    }

    if (const auto* node = dynamic_cast<const SexpPattern*>(&pattern)) {
        const auto& args = node->get_patterns();
        SexpArg arg{node->get_tag(), static_cast<std::int64_t>(args.size())};
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, arg});
        commands.push_back(Command{Operation::Jz, fail_label});

        for (std::size_t i = 0; i < args.size(); ++i) {
            value_path.push_back(i);
            compile_pattern(*args[i], value_path, fail_label, commands, ctx);
            value_path.pop_back();
        }
        return;
    }

    throw std::invalid_argument("unknown pattern node");
}

FuncInfo register_fun(const std::string& name, std::size_t params_count,
                      CompilerContext& ctx, bool allow_overwrite) {
    auto& funcs_map = ctx.current_fn().blocks.back().funcs;
    if (!allow_overwrite && funcs_map.contains(name)) {
        throw std::invalid_argument("duplicate function declaration in scope: " + name);
    }
    std::string label = ctx.make_label("L" + name);
    FuncInfo info{label, params_count};
    funcs_map[name] = info;
    return info;
}

void compile_fun_body(const FunDecl& fun, std::vector<Command>& commands,
                      CompilerContext& ctx, bool use_preregistered) {
    const std::string& name = fun.get_name();
    const auto& params = fun.get_params();

    FuncInfo info{};
    if (use_preregistered) {
        info = ctx.current_fn().blocks.back().funcs.at(name);
    } else {
        info = register_fun(name, params.size(), ctx, true);
        Location loc = ctx.declare_var(name);
        commands.push_back(Command{Operation::Func, FunRef{info.label, info.params_count}});
        commands.push_back(Command{Operation::St, loc});
    }

    std::size_t fn_slot = ctx.compiled_functions.size();
    ctx.compiled_functions.emplace_back();

    FunctionContext fn_ctx;
    fn_ctx.is_main = false;
    for (std::size_t i = 0; i < params.size(); ++i) {
        fn_ctx.params[params[i]] = i;
    }
    fn_ctx.blocks.push_back(BlockScope{});
    ctx.functions.push_back(std::move(fn_ctx));

    std::vector<Command> fn_commands;
    fn_commands.push_back(Command{Operation::Label, info.label});
    fn_commands.push_back(Command{Operation::Begin, BeginArg{info.label, params.size(), 0}});

    compile_stmt(fun.get_body(), fn_commands, ctx);

    fn_commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
    fn_commands.push_back(Command{Operation::End});
    std::get<BeginArg>(fn_commands[1].argument).locals_count = ctx.current_fn().max_locals;

    ctx.functions.pop_back();
    ctx.compiled_functions[fn_slot] = std::move(fn_commands);
}

void compile_stmt(const Stmt& stmt, std::vector<Command>& commands, CompilerContext& ctx) {
    if (dynamic_cast<const SkipStmt*>(&stmt) != nullptr) {
        return;
    }

    if (const auto* node = dynamic_cast<const ReadStmt*>(&stmt)) {
        commands.push_back(Command{Operation::Read});
        commands.push_back(Command{Operation::St, ctx.resolve_var(node->get_variable_name())});
        return;
    }

    if (const auto* node = dynamic_cast<const WriteStmt*>(&stmt)) {
        compile_expr(node->get_value(), commands, ctx);
        commands.push_back(Command{Operation::Write});
        return;
    }

    if (const auto* node = dynamic_cast<const SeqStmt*>(&stmt)) {
        compile_stmt(node->get_lhs(), commands, ctx);
        compile_stmt(node->get_rhs(), commands, ctx);
        return;
    }

    if (const auto* node = dynamic_cast<const AssignStmt*>(&stmt)) {
        compile_expr(node->get_src(), commands, ctx);
        commands.push_back(Command{Operation::St, ctx.resolve_var(node->get_dst_name())});
        return;
    }

    if (const auto* node = dynamic_cast<const AssignElemStmt*>(&stmt)) {
        compile_expr(node->get_dst(), commands, ctx);
        compile_expr(node->get_idx(), commands, ctx);
        compile_expr(node->get_src(), commands, ctx);
        commands.push_back(Command{Operation::Set});
        return;
    }

    if (const auto* node = dynamic_cast<const WhileStmt*>(&stmt)) {
        std::string body_lbl = ctx.make_label();
        std::string test_lbl = ctx.make_label();

        commands.push_back(Command{Operation::Jmp, test_lbl});
        commands.push_back(Command{Operation::Label, body_lbl});
        compile_stmt(node->get_body(), commands, ctx);
        commands.push_back(Command{Operation::Label, test_lbl});
        compile_expr(node->get_condition(), commands, ctx);
        commands.push_back(Command{Operation::Jnz, body_lbl});
        return;
    }

    if (const auto* node = dynamic_cast<const DoWhileStmt*>(&stmt)) {
        std::string start_lbl = ctx.make_label();

        commands.push_back(Command{Operation::Label, start_lbl});
        compile_stmt(node->get_body(), commands, ctx);
        compile_expr(node->get_condition(), commands, ctx);
        commands.push_back(Command{Operation::Jnz, start_lbl});
        return;
    }

    if (const auto* node = dynamic_cast<const IfStmt*>(&stmt)) {
        std::string else_lbl = ctx.make_label();
        std::string end_lbl = ctx.make_label();

        compile_expr(node->get_condition(), commands, ctx);
        commands.push_back(Command{Operation::Jz, else_lbl});
        compile_stmt(node->get_then_branch(), commands, ctx);
        commands.push_back(Command{Operation::Jmp, end_lbl});
        commands.push_back(Command{Operation::Label, else_lbl});
        compile_stmt(node->get_else_branch(), commands, ctx);
        commands.push_back(Command{Operation::Label, end_lbl});
        return;
    }

    if (const auto* node = dynamic_cast<const SwitchStmt*>(&stmt)) {
        compile_expr(node->get_value(), commands, ctx);
        std::string end_lbl = ctx.make_label();

        for (const auto& [pattern, branch] : node->get_cases()) {
            std::string fail_label = ctx.make_label();
            std::vector<std::size_t> value_path;

            ctx.push_block();
            compile_pattern(*pattern, value_path, fail_label, commands, ctx);
            compile_stmt(*branch, commands, ctx);
            ctx.pop_block();

            commands.push_back(Command{Operation::Jmp, end_lbl});
            commands.push_back(Command{Operation::Label, fail_label});
        }

        commands.push_back(Command{Operation::MatchFail});
        commands.push_back(Command{Operation::Label, end_lbl});
        commands.push_back(Command{Operation::Drop});
        return;
    }

    if (const auto* node = dynamic_cast<const ScopeStmt*>(&stmt)) {
        ctx.push_block();

        const auto& decls = node->get_decls();
        for (const auto& decl : decls) {
            if (const auto* fun = dynamic_cast<const FunDecl*>(decl.get())) {
                FuncInfo info = register_fun(fun->get_name(), fun->get_params().size(), ctx, false);
                Location loc = ctx.declare_var(fun->get_name());
                commands.push_back(Command{Operation::Func, FunRef{info.label, info.params_count}});
                commands.push_back(Command{Operation::St, loc});
            }
        }
        for (const auto& decl : decls) {
            if (dynamic_cast<const FunDecl*>(decl.get()) == nullptr) {
                compile_stmt(*decl, commands, ctx);
            }
        }
        for (const auto& decl : decls) {
            if (const auto* fun = dynamic_cast<const FunDecl*>(decl.get())) {
                compile_fun_body(*fun, commands, ctx, true);
            }
        }

        compile_stmt(node->get_body(), commands, ctx);
        ctx.pop_block();
        return;
    }

    if (const auto* node = dynamic_cast<const VarDecl*>(&stmt)) {
        if (node->has_init()) {
            compile_expr(node->get_init(), commands, ctx);
        } else {
            commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
        }
        Location loc = ctx.declare_var(node->get_name());
        commands.push_back(Command{Operation::St, loc});
        return;
    }

    if (const auto* node = dynamic_cast<const FunDecl*>(&stmt)) {
        compile_fun_body(*node, commands, ctx, false);
        return;
    }

    if (const auto* node = dynamic_cast<const ReturnStmt*>(&stmt)) {
        if (node->has_expr()) {
            compile_expr(node->get_expr(), commands, ctx);
        } else {
            commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
        }
        commands.push_back(Command{Operation::End});
        return;
    }

    if (const auto* node = dynamic_cast<const CallStmt*>(&stmt)) {
        compile_call(node->get_name(), node->get_args(), commands, ctx);
        commands.push_back(Command{Operation::Drop});
        return;
    }

    throw std::invalid_argument("unknown statement node");
}

} // namespace

std::vector<Command> compile(const Stmt& program) {
    CompilerContext ctx;

    FunctionContext main_ctx;
    main_ctx.is_main = true;
    main_ctx.blocks.push_back(BlockScope{});
    ctx.functions.push_back(std::move(main_ctx));

    std::vector<Command> main_commands;
    main_commands.push_back(Command{Operation::Label, std::string("main")});
    main_commands.push_back(Command{Operation::Begin, BeginArg{"main", 0, 0}});

    compile_stmt(program, main_commands, ctx);

    main_commands.push_back(Command{Operation::End});
    std::get<BeginArg>(main_commands[1].argument).locals_count = ctx.current_fn().max_locals;

    for (auto& fn_cmds : ctx.compiled_functions) {
        main_commands.insert(main_commands.end(),
                             std::make_move_iterator(fn_cmds.begin()),
                             std::make_move_iterator(fn_cmds.end()));
    }

    return main_commands;
}
