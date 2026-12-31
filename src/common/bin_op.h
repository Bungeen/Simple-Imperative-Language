#pragma once

#include <optional>
#include <stdexcept>
#include <string_view>

enum class BinOp {
    Or,
    And,
    Equal,
    NotEqual,
    LessEqual,
    Less,
    GreaterEqual,
    Greater,
    Add,
    Subtract,
    Multiply,
    Divide,
    Modulo,
};

struct BinOpInfo {
    BinOp op;
    std::string_view text;
    int precedence;
};

inline constexpr BinOpInfo kBinOps[] = {
    {BinOp::Or,           "!!", 1},
    {BinOp::And,          "&&", 2},
    {BinOp::Equal,        "==", 3},
    {BinOp::NotEqual,     "!=", 3},
    {BinOp::LessEqual,    "<=", 4},
    {BinOp::Less,         "<",  4},
    {BinOp::GreaterEqual, ">=", 4},
    {BinOp::Greater,      ">",  4},
    {BinOp::Add,          "+",  5},
    {BinOp::Subtract,     "-",  5},
    {BinOp::Multiply,     "*",  6},
    {BinOp::Divide,       "/",  6},
    {BinOp::Modulo,       "%",  6},
};

inline constexpr std::string_view bin_op_spelling(BinOp op) {
    for (const auto& info : kBinOps) {
        if (info.op == op) {
            return info.text;
        }
    }
    throw std::invalid_argument("unknown binary operator");
}

inline std::optional<BinOp> parse_bin_op(std::string_view text) {
    for (const auto& info : kBinOps) {
        if (info.text == text) {
            return info.op;
        }
    }
    return std::nullopt;
}
