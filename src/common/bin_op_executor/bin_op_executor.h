#pragma once

#include <cstdint>
#include <unordered_map>

#include "bin_op.h"
#include "value.h"

namespace sil {

class BinOpExecutor {
public:
    Value ExecuteBinOp(BinOp operation, const Value& lhs, const Value& rhs) const;

private:
    std::int64_t Compare(const Value& lhs, const Value& rhs) const;

    Value Sum(const Value& lhs, const Value& rhs) const;
    Value Sub(const Value& lhs, const Value& rhs) const;
    Value Mult(const Value& lhs, const Value& rhs) const;
    Value Div(const Value& lhs, const Value& rhs) const;
    Value Remainder(const Value& lhs, const Value& rhs) const;
    Value Equal(const Value& lhs, const Value& rhs) const;
    Value NotEqual(const Value& lhs, const Value& rhs) const;
    Value Less(const Value& lhs, const Value& rhs) const;
    Value Greater(const Value& lhs, const Value& rhs) const;
    Value LessEqual(const Value& lhs, const Value& rhs) const;
    Value GreaterEqual(const Value& lhs, const Value& rhs) const;
    Value And(const Value& lhs, const Value& rhs) const;
    Value Or(const Value& lhs, const Value& rhs) const;

    using BinOpPtr = Value (BinOpExecutor::*)(const Value&, const Value&) const;

    const std::unordered_map<BinOp, BinOpPtr> kBinOpMap_ = {
        {BinOp::Add, &BinOpExecutor::Sum},
        {BinOp::Subtract, &BinOpExecutor::Sub},
        {BinOp::Multiply, &BinOpExecutor::Mult},
        {BinOp::Divide, &BinOpExecutor::Div},
        {BinOp::Modulo, &BinOpExecutor::Remainder},
        {BinOp::Equal, &BinOpExecutor::Equal},
        {BinOp::NotEqual, &BinOpExecutor::NotEqual},
        {BinOp::Less, &BinOpExecutor::Less},
        {BinOp::Greater, &BinOpExecutor::Greater},
        {BinOp::LessEqual, &BinOpExecutor::LessEqual},
        {BinOp::GreaterEqual, &BinOpExecutor::GreaterEqual},
        {BinOp::And, &BinOpExecutor::And},
        {BinOp::Or, &BinOpExecutor::Or}
    };
};

} // namespace sil
