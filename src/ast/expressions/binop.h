#pragma once

#include "bin_op.h"

inline std::string_view spelling(BinOp op) {
    return bin_op_spelling(op);
}
