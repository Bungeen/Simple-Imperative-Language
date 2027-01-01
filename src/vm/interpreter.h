#pragma once

#include <memory>
#include <vector>

#include "bin_op_executor.h"
#include "command.h"
#include "input_provider.h"
#include "output_provider.h"
#include "value.h"

namespace sil::vm {

class Interpreter {
public:
    Interpreter(std::unique_ptr<InputProvider> input_provider,
                std::unique_ptr<OutputProvider> output_provider);

    void interpret(std::vector<Command> program);

private:
    std::unique_ptr<InputProvider> input_provider_;
    std::unique_ptr<OutputProvider> output_provider_;
    sil::BinOpExecutor bin_op_executor_;
};

} // namespace sil::vm
