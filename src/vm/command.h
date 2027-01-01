#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "bin_op.h"
#include "value.h"

enum class Operation {
    Read,
    Write,
    Ld,
    St,
    Const,
    Binop,
    Label,
    Jmp,
    Jz,
    Jnz,
    Array,
    String,
    Length,
    Elem,
    Set,
    Sexp,
    Patt,
    Dup,
    Drop,
    Begin,
    Call,
    Func,
    CallInd,
    MatchFail,
    End
};

struct SexpArg {
    std::string tag;
    std::int64_t count = 0;
};

struct GlobLoc {
    std::string name;
};

struct ArgLoc {
    std::size_t index = 0;
};

struct LocalLoc {
    std::size_t index = 0;
};

using Location = std::variant<GlobLoc, ArgLoc, LocalLoc>;

struct BeginArg {
    std::string label;
    std::size_t args_count = 0;
    std::size_t locals_count = 0;
};

struct CallArg {
    std::string label;
    std::size_t args_count = 0;
};

using CommandArgument = std::variant<
    std::monostate,
    std::string,
    std::int64_t,
    BinOp,
    SexpArg,
    Location,
    BeginArg,
    CallArg,
    FunRef
>;

struct Command {
    Operation operation;
    CommandArgument argument{};
};
