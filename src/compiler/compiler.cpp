#include "compiler.h"

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

static const std::unordered_map<std::string, BinOp> kBinOpMap{
    {"!!", BinOp::Or},
    {"&&", BinOp::And},
    {"==", BinOp::Equal},
    {"!=", BinOp::NotEqual},
    {"<=", BinOp::LessEqual},
    {">=", BinOp::GreaterEqual},
    {">", BinOp::Greater},
    {"<", BinOp::Less},
    {"+", BinOp::Add},
    {"-", BinOp::Subtract},
    {"*", BinOp::Multiply},
    {"/", BinOp::Divide},
    {"%", BinOp::Modulo}
};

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
    std::vector<FunctionContext> functions;
    std::vector<std::vector<Command>> compiled_functions;
    std::unordered_set<std::string> used_globals;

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

    Location resolve_var(const std::string& name, const std::string& path) {
        const FunctionContext& fn = current_fn();

        for (auto it = fn.blocks.rbegin(); it != fn.blocks.rend(); ++it) {
            auto found = it->vars.find(name);
            if (found != it->vars.end()) {
                return found->second;
            }
        }

        if (!fn.is_main) {
            auto param_it = fn.params.find(name);
            if (param_it != fn.params.end()) {
                return ArgLoc{param_it->second};
            }

            for (std::size_t i = functions.size() - 1; i > 1; --i) {
                const FunctionContext& outer = functions[i - 1];
                if (outer.params.contains(name)) {
                    throw std::invalid_argument(path + ": cannot access parameter of enclosing function: " + name);
                }
                for (const auto& block : outer.blocks) {
                    if (block.vars.contains(name)) {
                        throw std::invalid_argument(path + ": cannot access local variable of enclosing function: " + name);
                    }
                }
            }
        }

        const FunctionContext& main_fn = functions.front();
        for (auto it = main_fn.blocks.rbegin(); it != main_fn.blocks.rend(); ++it) {
            auto found = it->vars.find(name);
            if (found != it->vars.end()) {
                if (!fn.is_main && std::holds_alternative<LocalLoc>(found->second)) {
                    throw std::invalid_argument(path + ": cannot access local variable of enclosing function: " + name);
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

    std::optional<Location> try_resolve_local_or_param_var(const std::string& name) const {
        const FunctionContext& fn = current_fn();
        for (auto it = fn.blocks.rbegin(); it != fn.blocks.rend(); ++it) {
            if (it->funcs.contains(name)) {
                return std::nullopt;
            }
            if (auto found = it->vars.find(name); found != it->vars.end()) {
                return found->second;
            }
        }
        if (!fn.is_main) {
            if (auto param_it = fn.params.find(name); param_it != fn.params.end()) {
                return ArgLoc{param_it->second};
            }
        }
        return std::nullopt;
    }

    FuncInfo resolve_func(const std::string& name, const std::string& path) const {
        if (auto info = try_resolve_func(name)) {
            return *info;
        }
        throw std::invalid_argument(path + ": undeclared function: " + name);
    }
};

[[noreturn]] static void fail(const std::string& path, const std::string& message) {
    throw std::invalid_argument(path + ": " + message);
}

static std::string field_path(const std::string& path, const std::string& name) {
    return path + "." + name;
}

static void check_object(const nlohmann::json& value, const std::string& path) {
    if (!value.is_object()) {
        fail(path, "expected an object");
    }
}

static void check_fields(const nlohmann::json& value, const std::string& path,
                         std::initializer_list<std::string> required,
                         std::initializer_list<std::string> optional = {}) {
    check_object(value, path);

    for (const std::string& name : required) {
        if (!value.contains(name)) {
            fail(path, "missing field: " + name);
        }
    }

    for (const auto& field : value.items()) {
        bool known = false;

        for (const std::string& name : required) {
            if (field.key() == name) {
                known = true;
                break;
            }
        }

        for (const std::string& name : optional) {
            if (field.key() == name) {
                known = true;
                break;
            }
        }

        if (!known) {
            fail(path, "unknown field: " + field.key());
        }
    }
}

static std::string identifier(const nlohmann::json& value, const std::string& path) {
    if (!value.is_string()) {
        fail(path, "expected an identifier string");
    }

    std::string name = value.get<std::string>();

    if (name.empty()) {
        fail(path, "identifier can't be empty");
    }

    char c = name.front();
    bool is_letter = (c >= 'a' && c <= 'z');
    if (!is_letter) {
        fail(path, "identifier can't start with non-lowercase letter");
    }

    for (char ch : name) {
        bool is_valid = (ch >= 'a' && ch <= 'z') ||
                        (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') ||
                        ch == '_' || ch == '\'';
        if (!is_valid) {
            fail(path, "invalid character in identifier");
        }
    }

    return name;
}

static std::int64_t constant(const nlohmann::json& value, const std::string& path) {
    if (!value.is_number_integer()) {
        fail(path, "expected an int64 integer");
    }

    if (value.is_number_unsigned()) {
        std::uint64_t number = value.get<std::uint64_t>();
        std::uint64_t maximum = std::numeric_limits<std::int64_t>::max();

        if (number > maximum) {
            fail(path, "constant is outside the int64 range");
        }
    }

    return value.get<std::int64_t>();
}

static BinOp operation(const nlohmann::json& value, const std::string& path) {
    if (!value.is_string()) {
        fail(path, "expected a bin operation string");
    }

    std::string text = value.get<std::string>();
    auto it = kBinOpMap.find(text);
    if (it != kBinOpMap.end()) {
        return it->second;
    }

    fail(path, "unknown binary operator: " + text);
}

static void compile_expression(const nlohmann::json& value, const std::string& path,
                               std::vector<Command>& commands, CompilerContext& ctx);
static void compile_statement(const nlohmann::json& value, const std::string& path,
                              std::vector<Command>& commands, CompilerContext& ctx);

static void compile_call_common(const nlohmann::json& call_json, const std::string& call_path,
                                std::vector<Command>& commands, CompilerContext& ctx) {
    check_object(call_json, call_path);

    std::string name;
    for (const auto& key : {"fun", "name", "var"}) {
        if (call_json.contains(key)) {
            name = identifier(call_json.at(key), field_path(call_path, key));
            break;
        }
    }

    if (name.empty()) {
        fail(call_path, "missing function name in call");
    }

    std::size_t arg_count = 0;
    std::string args_key = call_json.contains("args") ? "args" : "params";
    if (call_json.contains(args_key)) {
        const auto& args_json = call_json.at(args_key);
        if (!args_json.is_array()) {
            fail(field_path(call_path, args_key), "expected array of arguments");
        }

        arg_count = args_json.size();
        for (std::size_t i = 0; i < args_json.size(); ++i) {
            std::string arg_path = field_path(call_path, args_key) + "[" + std::to_string(i) + "]";
            compile_expression(args_json[i], arg_path, commands, ctx);
        }
    }

    if (auto var_loc = ctx.try_resolve_local_or_param_var(name)) {
        commands.push_back(Command{Operation::Ld, *var_loc});
        commands.push_back(Command{Operation::CallInd, static_cast<std::int64_t>(arg_count)});
        return;
    }

    if (auto func = ctx.try_resolve_func(name)) {
        if (arg_count != func->params_count) {
            fail(call_path, "argument count mismatch in call to " + name);
        }
        commands.push_back(Command{Operation::Call, CallArg{func->label, arg_count}});
        return;
    }

    Location loc = ctx.resolve_var(name, call_path);
    commands.push_back(Command{Operation::Ld, loc});
    commands.push_back(Command{Operation::CallInd, static_cast<std::int64_t>(arg_count)});
}

static void compile_expression(const nlohmann::json& value, const std::string& path,
                               std::vector<Command>& commands, CompilerContext& ctx) {
    check_object(value, path);

    if (value.contains("const")) {
        check_fields(value, path, {"const"});
        std::int64_t number = constant(value.at("const"), field_path(path, "const"));
        commands.push_back(Command{Operation::Const, number});
        return;
    }

    if (value.contains("string")) {
        check_fields(value, path, {"string"});
        if (!value.at("string").is_string()) {
            fail(field_path(path, "string"), "expected a string");
        }
        commands.push_back(Command{Operation::String, value.at("string").get<std::string>()});
        return;
    }

    if (value.contains("var")) {
        check_fields(value, path, {"var"});
        std::string name = identifier(value.at("var"), field_path(path, "var"));
        commands.push_back(Command{Operation::Ld, ctx.resolve_var(name, path)});
        return;
    }

    if (value.contains("binop")) {
        check_fields(value, path, {"binop", "left", "right"});
        BinOp op = operation(value.at("binop"), field_path(path, "binop"));
        compile_expression(value.at("left"), field_path(path, "left"), commands, ctx);
        compile_expression(value.at("right"), field_path(path, "right"), commands, ctx);
        commands.push_back(Command{Operation::Binop, op});
        return;
    }

    if (value.contains("length")) {
        check_fields(value, path, {"length"});
        compile_expression(value.at("length"), field_path(path, "length"), commands, ctx);
        commands.push_back(Command{Operation::Length});
        return;
    }

    if (value.contains("elem")) {
        check_fields(value, path, {"elem", "index"});
        compile_expression(value.at("elem"), field_path(path, "elem"), commands, ctx);
        compile_expression(value.at("index"), field_path(path, "index"), commands, ctx);
        commands.push_back(Command{Operation::Elem});
        return;
    }

    if (value.contains("array")) {
        check_fields(value, path, {"array"});
        const auto& arr = value.at("array");
        if (!arr.is_array()) {
            fail(field_path(path, "array"), "expected an array");
        }
        for (std::size_t i = 0; i < arr.size(); ++i) {
            compile_expression(arr[i], field_path(path, "array[" + std::to_string(i) + "]"), commands, ctx);
        }
        commands.push_back(Command{Operation::Array, static_cast<std::int64_t>(arr.size())});
        return;
    }

    if (value.contains("sexp")) {
        check_fields(value, path, {"sexp", "args"});
        if (!value.at("sexp").is_string()) {
            fail(field_path(path, "sexp"), "expected a sexp tag string");
        }
        std::string tag = value.at("sexp").get<std::string>();
        const auto& args = value.at("args");
        if (!args.is_array()) {
            fail(field_path(path, "args"), "expected an array of arguments");
        }
        for (std::size_t i = 0; i < args.size(); ++i) {
            compile_expression(args[i], field_path(path, "args[" + std::to_string(i) + "]"), commands, ctx);
        }
        commands.push_back(Command{Operation::Sexp, SexpArg{std::move(tag), static_cast<std::int64_t>(args.size())}});
        return;
    }

    if (value.contains("call")) {
        check_fields(value, path, {"call"});
        compile_call_common(value.at("call"), field_path(path, "call"), commands, ctx);
        return;
    }

    fail(path, "unknown expression; expected const, string, var, binop, length, elem, array, sexp or call");
}

static void compile_path(const std::vector<std::size_t>& path, std::vector<Command>& commands) {
    commands.push_back(Command{Operation::Dup});

    for (std::size_t pos : path) {
        commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(pos)});
        commands.push_back(Command{Operation::Elem});
    }
}

static void compile_pattern(const nlohmann::json& value, const std::string& path,
                            std::vector<std::size_t>& value_path, const std::string& fail_label,
                            std::vector<Command>& commands, CompilerContext& ctx) {
    if (value.is_number()) {
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Const, constant(value, path)});
        commands.push_back(Command{Operation::Binop, BinOp::Equal});
        commands.push_back(Command{Operation::Jz, fail_label});
        return;
    }

    if (value.is_string() && std::string_view(value)[0] == '#') {
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, std::string(value)});
        commands.push_back(Command{Operation::Jz, fail_label});
        return;
    }

    if (value.is_string()) {
        compile_path(value_path, commands);
        commands.push_back(Command{Operation::String, std::string(value)});
        commands.push_back(Command{Operation::Binop, BinOp::Equal});
        commands.push_back(Command{Operation::Jz, fail_label});
        return;
    }

    if (value.contains("wildcard")) {
        return;
    }

    if (value.contains("bind")) {
        check_fields(value.at("bind"), field_path(path, "bind"), {"pattern", "name"});

        const nlohmann::json& bind = value.at("bind");
        const std::string bind_path = field_path(path, "bind");

        compile_pattern(bind.at("pattern"), field_path(bind_path, "pattern"), value_path, fail_label, commands, ctx);

        std::string name = identifier(bind.at("name"), field_path(bind_path, "name"));
        Location loc = ctx.declare_var(name);

        compile_path(value_path, commands);
        commands.push_back(Command{Operation::St, loc});

        return;
    }

    if (value.contains("array")) {
        check_fields(value, path, {"array"});

        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, std::string("#array")});
        commands.push_back(Command{Operation::Jz, fail_label});

        const nlohmann::json& params = value.at("array");

        for (std::size_t i = 0; i < params.size(); ++i) {
            std::string elem_path = path + ".array[" + std::to_string(i) + "]";

            value_path.push_back(i);
            compile_pattern(value.at("array")[i], elem_path, value_path, fail_label, commands, ctx);
            value_path.pop_back();
        }

        return;
    }

    if (value.contains("sexp")) {
        check_fields(value, path, {"sexp", "args"});

        const nlohmann::json& params = value.at("args");

        SexpArg arg = SexpArg{value.at("sexp"), static_cast<std::int64_t>(params.size())};

        compile_path(value_path, commands);
        commands.push_back(Command{Operation::Patt, arg});
        commands.push_back(Command{Operation::Jz, fail_label});

        for (std::size_t i = 0; i < params.size(); ++i) {
            std::string elem_path = path + ".args[" + std::to_string(i) + "]";

            value_path.push_back(i);
            compile_pattern(value.at("args")[i], elem_path, value_path, fail_label, commands, ctx);
            value_path.pop_back();
        }

        return;
    }

    fail(path, "unknown pattern format");
}

static void compile_case(const nlohmann::json& value, const std::string& path, const std::string& end_label,
                         std::vector<Command>& commands, CompilerContext& ctx) {
    check_object(value, path);
    check_fields(value, path, {"pattern", "branch"});

    std::string fail_label = ctx.make_label();
    std::vector<std::size_t> value_path;

    ctx.push_block();
    compile_pattern(value.at("pattern"), field_path(path, "pattern"), value_path, fail_label, commands, ctx);
    compile_statement(value.at("branch"), field_path(path, "branch"), commands, ctx);
    ctx.pop_block();

    commands.push_back(Command{Operation::Jmp, end_label});
    commands.push_back(Command{Operation::Label, fail_label});
}

static void compile_single_var_decl(const nlohmann::json& value, const std::string& path,
                                    std::vector<Command>& commands, CompilerContext& ctx) {
    if (value.is_string()) {
        std::string name = identifier(value, path);
        Location loc = ctx.declare_var(name);
        commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
        commands.push_back(Command{Operation::St, loc});
        return;
    }

    check_object(value, path);
    std::string name;
    for (const auto& key : {"name", "var"}) {
        if (value.contains(key)) {
            name = identifier(value.at(key), field_path(path, key));
            break;
        }
    }
    if (name.empty()) {
        fail(path, "missing variable name in var declaration");
    }

    bool has_init = false;
    for (const auto& key : {"value", "init", "src", "expr"}) {
        if (value.contains(key)) {
            compile_expression(value.at(key), field_path(path, key), commands, ctx);
            has_init = true;
            break;
        }
    }
    if (!has_init) {
        commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
    }

    Location loc = ctx.declare_var(name);
    commands.push_back(Command{Operation::St, loc});
}

static void compile_var_decl(const nlohmann::json& value, const std::string& path,
                             std::vector<Command>& commands, CompilerContext& ctx) {
    if (value.is_array()) {
        for (std::size_t i = 0; i < value.size(); ++i) {
            compile_single_var_decl(value[i], path + "[" + std::to_string(i) + "]", commands, ctx);
        }
        return;
    }
    compile_single_var_decl(value, path, commands, ctx);
}

static std::vector<std::string> parse_param_names(const nlohmann::json& obj, const std::string& path) {
    std::vector<std::string> params;
    std::string params_key = obj.contains("args") ? "args" : "params";
    if (obj.contains(params_key)) {
        const auto& params_json = obj.at(params_key);
        if (!params_json.is_array()) {
            fail(field_path(path, params_key), "expected array of parameter names");
        }
        for (std::size_t i = 0; i < params_json.size(); ++i) {
            std::string p_path = field_path(path, params_key) + "[" + std::to_string(i) + "]";
            params.push_back(identifier(params_json[i], p_path));
        }
    }
    return params;
}

static FuncInfo register_fun(const std::string& name, std::size_t params_count,
                             const std::string& path, CompilerContext& ctx, bool allow_overwrite) {
    auto& funcs_map = ctx.current_fn().blocks.back().funcs;
    if (!allow_overwrite && funcs_map.contains(name)) {
        fail(path, "duplicate function declaration in scope: " + name);
    }
    std::string label = ctx.make_label("L" + name);
    FuncInfo info{label, params_count};
    funcs_map[name] = info;
    return info;
}

static void compile_fun_body(const std::string& name, const std::vector<std::string>& params,
                             const nlohmann::json& body_json, const std::string& body_path,
                             CompilerContext& ctx, bool use_preregistered) {
    FuncInfo info = use_preregistered
        ? ctx.current_fn().blocks.back().funcs.at(name)
        : register_fun(name, params.size(), body_path, ctx, true);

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

    compile_statement(body_json, body_path, fn_commands, ctx);

    fn_commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
    fn_commands.push_back(Command{Operation::End});
    std::get<BeginArg>(fn_commands[1].argument).locals_count = ctx.current_fn().max_locals;

    ctx.functions.pop_back();
    ctx.compiled_functions[fn_slot] = std::move(fn_commands);
}

static void compile_fun_decl(const nlohmann::json& value, const std::string& path,
                             CompilerContext& ctx, bool use_preregistered) {
    check_object(value, path);
    std::string name;
    for (const auto& key : {"name", "var"}) {
        if (value.contains(key)) {
            name = identifier(value.at(key), field_path(path, key));
            break;
        }
    }
    if (name.empty()) {
        fail(path, "missing function name in fun declaration");
    }

    std::vector<std::string> params = parse_param_names(value, path);
    if (!value.contains("body")) {
        fail(path, "missing body in function declaration");
    }

    compile_fun_body(name, params, value.at("body"), field_path(path, "body"), ctx, use_preregistered);
}

struct ExtractedFunDecl {
    std::string name;
    const nlohmann::json* fun_obj = nullptr;
    std::string fun_path;
};

static std::optional<ExtractedFunDecl> extract_fun_decl(const nlohmann::json& value, const std::string& path) {
    if (!value.is_object()) {
        return std::nullopt;
    }
    if (value.contains("name") && value.contains("spec")) {
        const auto& spec = value.at("spec");
        if (spec.is_object() && spec.contains("fun")) {
            std::string name = identifier(value.at("name"), field_path(path, "name"));
            const auto& fun_obj = spec.at("fun");
            std::string fun_path = field_path(field_path(path, "spec"), "fun");
            check_object(fun_obj, fun_path);
            return ExtractedFunDecl{std::move(name), &fun_obj, std::move(fun_path)};
        }
        return std::nullopt;
    }
    if (value.contains("fun")) {
        const auto& fun_obj = value.at("fun");
        std::string fun_path = field_path(path, "fun");
        check_object(fun_obj, fun_path);
        std::string name;
        for (const auto& key : {"name", "var"}) {
            if (fun_obj.contains(key)) {
                name = identifier(fun_obj.at(key), field_path(fun_path, key));
                break;
            }
        }
        if (name.empty()) {
            fail(fun_path, "missing function name in fun declaration");
        }
        return ExtractedFunDecl{std::move(name), &fun_obj, std::move(fun_path)};
    }
    return std::nullopt;
}

static void preregister_decl_fun(const nlohmann::json& value, const std::string& path,
                                 std::vector<Command>& commands, CompilerContext& ctx) {
    if (auto fun = extract_fun_decl(value, path)) {
        std::vector<std::string> params = parse_param_names(*fun->fun_obj, fun->fun_path);
        FuncInfo info = register_fun(fun->name, params.size(), fun->fun_path, ctx, false);
        Location loc = ctx.declare_var(fun->name);
        commands.push_back(Command{Operation::Func, FunRef{info.label, info.params_count}});
        commands.push_back(Command{Operation::St, loc});
    }
}

static void compile_decl_non_fun(const nlohmann::json& value, const std::string& path,
                                 std::vector<Command>& commands, CompilerContext& ctx) {
    check_object(value, path);

    if (extract_fun_decl(value, path).has_value()) {
        return;
    }

    if (value.contains("name") && value.contains("spec")) {
        std::string name = identifier(value.at("name"), field_path(path, "name"));
        const auto& spec = value.at("spec");
        std::string spec_path = field_path(path, "spec");

        if (spec.is_string() && spec.get<std::string>() == "var") {
            Location loc = ctx.declare_var(name);
            commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
            commands.push_back(Command{Operation::St, loc});
            return;
        }

        if (spec.is_object() && spec.contains("var")) {
            const auto& var_obj = spec.at("var");
            std::string var_path = field_path(spec_path, "var");
            bool has_init = false;
            if (var_obj.is_object()) {
                for (const auto& key : {"value", "init", "src", "expr"}) {
                    if (var_obj.contains(key)) {
                        compile_expression(var_obj.at(key), field_path(var_path, key), commands, ctx);
                        has_init = true;
                        break;
                    }
                }
            }
            if (!has_init) {
                commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
            }
            Location loc = ctx.declare_var(name);
            commands.push_back(Command{Operation::St, loc});
            return;
        }
    }

    if (value.contains("var")) {
        compile_var_decl(value.at("var"), field_path(path, "var"), commands, ctx);
        return;
    }

    compile_statement(value, path, commands, ctx);
}

static void compile_decl_fun(const nlohmann::json& value, const std::string& path, CompilerContext& ctx) {
    if (auto fun = extract_fun_decl(value, path)) {
        std::vector<std::string> params = parse_param_names(*fun->fun_obj, fun->fun_path);
        if (!fun->fun_obj->contains("body")) {
            fail(fun->fun_path, "missing body in function declaration");
        }
        compile_fun_body(fun->name, params, fun->fun_obj->at("body"),
                         field_path(fun->fun_path, "body"), ctx, true);
    }
}

static void compile_statement(const nlohmann::json& value, const std::string& path,
                              std::vector<Command>& commands, CompilerContext& ctx) {
    if (value.is_string() && value.get<std::string>() == "skip") {
        return;
    }

    check_object(value, path);

    if (value.size() != 1) {
        fail(path, "a statement must have exactly one node tag");
    }

    std::string tag = value.begin().key();
    const auto& body = value.at(tag);
    std::string here = field_path(path, tag);

    if (tag == "read") {
        std::string name = identifier(body, here);
        commands.push_back(Command{Operation::Read});
        commands.push_back(Command{Operation::St, ctx.resolve_var(name, here)});
        return;
    }

    if (tag == "write") {
        compile_expression(body, here, commands, ctx);
        commands.push_back(Command{Operation::Write});
        return;
    }

    if (tag == "skip") {
        if (!body.is_null()) {
            fail(here, "expected null");
        }
        return;
    }

    if (tag == "seq") {
        check_fields(body, here, {"left", "right"});
        compile_statement(body.at("left"), field_path(here, "left"), commands, ctx);
        compile_statement(body.at("right"), field_path(here, "right"), commands, ctx);
        return;
    }

    if (tag == "assn") {
        check_fields(body, here, {"dst", "src"});
        std::string dst = identifier(body.at("dst"), field_path(here, "dst"));
        compile_expression(body.at("src"), field_path(here, "src"), commands, ctx);
        commands.push_back(Command{Operation::St, ctx.resolve_var(dst, here)});
        return;
    }

    if (tag == "set") {
        check_fields(body, here, {"dst", "idx", "value"});
        compile_expression(body.at("dst"), field_path(here, "dst"), commands, ctx);
        compile_expression(body.at("idx"), field_path(here, "idx"), commands, ctx);
        compile_expression(body.at("value"), field_path(here, "value"), commands, ctx);
        commands.push_back(Command{Operation::Set});
        return;
    }

    if (tag == "while") {
        check_fields(body, here, {"cond", "body"});

        std::string body_lbl = ctx.make_label();
        std::string test_lbl = ctx.make_label();

        commands.push_back(Command{Operation::Jmp, test_lbl});
        commands.push_back(Command{Operation::Label, body_lbl});
        compile_statement(body.at("body"), field_path(here, "body"), commands, ctx);
        commands.push_back(Command{Operation::Label, test_lbl});
        compile_expression(body.at("cond"), field_path(here, "cond"), commands, ctx);
        commands.push_back(Command{Operation::Jnz, body_lbl});
        return;
    }

    if (tag == "do_while" || tag == "do") {
        check_fields(body, here, {"body", "cond"});

        std::string start_lbl = ctx.make_label();

        commands.push_back(Command{Operation::Label, start_lbl});
        compile_statement(body.at("body"), field_path(here, "body"), commands, ctx);
        compile_expression(body.at("cond"), field_path(here, "cond"), commands, ctx);
        commands.push_back(Command{Operation::Jnz, start_lbl});
        return;
    }

    if (tag == "if") {
        check_fields(body, here, {"cond", "then", "else"});

        std::string else_lbl = ctx.make_label();
        std::string end_lbl = ctx.make_label();

        compile_expression(body.at("cond"), field_path(here, "cond"), commands, ctx);
        commands.push_back(Command{Operation::Jz, else_lbl});
        compile_statement(body.at("then"), field_path(here, "then"), commands, ctx);
        commands.push_back(Command{Operation::Jmp, end_lbl});
        commands.push_back(Command{Operation::Label, else_lbl});
        compile_statement(body.at("else"), field_path(here, "else"), commands, ctx);
        commands.push_back(Command{Operation::Label, end_lbl});
        return;
    }

    if (tag == "switch") {
        check_fields(body, here, {"scrutinee", "branches"});

        compile_expression(body.at("scrutinee"), field_path(here, "scrutinee"), commands, ctx);

        const nlohmann::json& branches = body.at("branches");
        std::string end_lbl = ctx.make_label();

        for (std::size_t i = 0; i < branches.size(); ++i) {
            std::string elem_path = path + ".switch.branches[" + std::to_string(i) + "]";
            compile_case(branches[i], elem_path, end_lbl, commands, ctx);
        }

        commands.push_back(Command{Operation::Label, end_lbl});
        commands.push_back(Command{Operation::Drop});
        return;
    }

    if (tag == "scope") {
        check_object(body, here);
        ctx.push_block();

        if (body.contains("decls")) {
            const auto& decls_json = body.at("decls");
            if (!decls_json.is_array()) {
                fail(field_path(here, "decls"), "expected array of declarations");
            }
            for (std::size_t i = 0; i < decls_json.size(); ++i) {
                std::string decl_path = field_path(here, "decls") + "[" + std::to_string(i) + "]";
                preregister_decl_fun(decls_json[i], decl_path, commands, ctx);
            }
            for (std::size_t i = 0; i < decls_json.size(); ++i) {
                std::string decl_path = field_path(here, "decls") + "[" + std::to_string(i) + "]";
                compile_decl_non_fun(decls_json[i], decl_path, commands, ctx);
            }
            for (std::size_t i = 0; i < decls_json.size(); ++i) {
                std::string decl_path = field_path(here, "decls") + "[" + std::to_string(i) + "]";
                compile_decl_fun(decls_json[i], decl_path, ctx);
            }
        }

        if (body.contains("body")) {
            const auto& body_json = body.at("body");
            if (body_json.is_array()) {
                for (std::size_t i = 0; i < body_json.size(); ++i) {
                    std::string stmt_path = field_path(here, "body") + "[" + std::to_string(i) + "]";
                    compile_statement(body_json[i], stmt_path, commands, ctx);
                }
            } else {
                compile_statement(body_json, field_path(here, "body"), commands, ctx);
            }
        }

        ctx.pop_block();
        return;
    }

    if (tag == "return") {
        if (body.is_null()) {
            commands.push_back(Command{Operation::Const, static_cast<std::int64_t>(0)});
        } else if (body.is_object() && (body.contains("expr") || body.contains("value"))) {
            const std::string key = body.contains("expr") ? "expr" : "value";
            compile_expression(body.at(key), field_path(here, key), commands, ctx);
        } else {
            compile_expression(body, here, commands, ctx);
        }
        commands.push_back(Command{Operation::End});
        return;
    }

    if (tag == "call") {
        compile_call_common(body, here, commands, ctx);
        commands.push_back(Command{Operation::Drop});
        return;
    }

    if (tag == "var") {
        compile_var_decl(body, here, commands, ctx);
        return;
    }

    if (tag == "fun") {
        compile_fun_decl(body, here, ctx, false);
        return;
    }

    fail(here, "unknown statement tag");
}

std::vector<Command> compile(const nlohmann::json& input) {
    CompilerContext ctx;

    FunctionContext main_ctx;
    main_ctx.is_main = true;
    main_ctx.blocks.push_back(BlockScope{});
    ctx.functions.push_back(std::move(main_ctx));

    std::vector<Command> main_commands;
    main_commands.push_back(Command{Operation::Label, std::string("main")});
    main_commands.push_back(Command{Operation::Begin, BeginArg{"main", 0, 0}});

    compile_statement(input, "$", main_commands, ctx);

    main_commands.push_back(Command{Operation::End});
    std::get<BeginArg>(main_commands[1].argument).locals_count = ctx.current_fn().max_locals;

    for (auto& fn_cmds : ctx.compiled_functions) {
        main_commands.insert(main_commands.end(),
                             std::make_move_iterator(fn_cmds.begin()),
                             std::make_move_iterator(fn_cmds.end()));
    }

    return main_commands;
}
