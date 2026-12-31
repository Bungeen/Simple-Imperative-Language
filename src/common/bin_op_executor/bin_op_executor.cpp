#include "bin_op_executor.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <vector>

namespace sil {

Value BinOpExecutor::ExecuteBinOp(BinOp operation, const Value& lhs, const Value& rhs) const {
    return std::invoke(kBinOpMap_.at(operation), this, lhs, rhs);
}

Value BinOpExecutor::Sum(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> Value {
            throw std::logic_error("Invalid types for sum");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> Value {
            return lhs + rhs;
        },
        [](const std::shared_ptr<std::string>& lhs,
           const std::shared_ptr<std::string>& rhs) -> Value {
            return std::make_shared<std::string>(*lhs + *rhs);
        },
        [](const std::shared_ptr<std::string>& lhs, std::int64_t rhs) -> Value {
            return std::make_shared<std::string>(*lhs + std::to_string(rhs));
        },
        [](std::int64_t lhs, const std::shared_ptr<std::string>& rhs) -> Value {
            return std::make_shared<std::string>(std::to_string(lhs) + *rhs);
        },
        [](const std::shared_ptr<List>& lhs, const std::shared_ptr<List>& rhs) -> Value {
            std::vector<Value> res(lhs->begin(), lhs->end());
            res.insert(res.end(), rhs->begin(), rhs->end());
            return std::make_shared<List>(std::move(res));
        }
    };

    return std::visit(operations, lhs, rhs);
}

Value BinOpExecutor::Sub(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> Value {
            throw std::logic_error("Invalid types for sub");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> Value {
            return lhs - rhs;
        },
        [](const std::shared_ptr<std::string>& lhs,
           const std::shared_ptr<std::string>& rhs) -> Value {
            if (lhs->ends_with(*rhs)) {
                return std::make_shared<std::string>(lhs->substr(0, lhs->size() - rhs->size()));
            }
            return lhs;
        }
    };

    return std::visit(operations, lhs, rhs);
}

Value BinOpExecutor::Mult(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> Value {
            throw std::logic_error("Invalid types for mult");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> Value {
            return lhs * rhs;
        }
    };

    return std::visit(operations, lhs, rhs);
}

Value BinOpExecutor::Div(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> Value {
            throw std::logic_error("Invalid types for div");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> Value {
            if (rhs == 0) {
                throw std::runtime_error("Division by zero");
            }
            if (lhs == std::numeric_limits<std::int64_t>::min() && rhs == -1) {
                throw std::overflow_error("Integer overflow in division");
            }
            return lhs / rhs;
        }
    };

    return std::visit(operations, lhs, rhs);
}

Value BinOpExecutor::Remainder(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> Value {
            throw std::logic_error("Invalid types for remainder");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> Value {
            if (rhs == 0) {
                throw std::runtime_error("Division by zero");
            }
            if (lhs == std::numeric_limits<std::int64_t>::min() && rhs == -1) {
                throw std::overflow_error("Integer overflow in remainder");
            }
            return lhs % rhs;
        }
    };

    return std::visit(operations, lhs, rhs);
}

std::int64_t BinOpExecutor::Compare(const Value& lhs, const Value& rhs) const {
    auto operations = Overload{
        [](auto, auto) -> std::int64_t {
            throw std::logic_error("Invalid types for compare");
        },
        [](std::int64_t lhs, std::int64_t rhs) -> std::int64_t {
            return static_cast<std::int64_t>(lhs > rhs) - static_cast<std::int64_t>(lhs < rhs);
        },
        [](const std::shared_ptr<std::string>& lhs,
           const std::shared_ptr<std::string>& rhs) -> std::int64_t {
            return lhs->compare(*rhs);
        }
    };

    return std::visit(operations, lhs, rhs);
}

Value BinOpExecutor::Equal(const Value& lhs, const Value& rhs) const {
    auto equal = Overload{
        [](auto lhs, auto rhs) -> std::int64_t {
            throw std::logic_error(std::string("Invalid types for equal: ") + typeid(lhs).name() + " and " + typeid(rhs).name());
        },
        [](std::int64_t lhs, std::int64_t rhs) -> std::int64_t {
            return lhs == rhs;
        },
        [](const std::shared_ptr<std::string>& lhs,
           const std::shared_ptr<std::string>& rhs) -> std::int64_t {
            return *lhs == *rhs;
        },
        [this](const std::shared_ptr<List>& lhs, const std::shared_ptr<List>& rhs) -> std::int64_t {
            if (lhs->size() != rhs->size()) {
                return 0;
            }
            for (std::size_t i = 0; i < lhs->size(); ++i) {
                if (!Equal(lhs->at(i), rhs->at(i)).to_bool()) {
                    return 0;
                }
            }
            return 1;
        },
        [this](const std::shared_ptr<Sexp>& lhs, const std::shared_ptr<Sexp>& rhs) -> std::int64_t {
            if (lhs->tag != rhs->tag || lhs->values.size() != rhs->values.size()) {
                return 0;
            }
            for (std::size_t i = 0; i < lhs->values.size(); ++i) {
                if (!Equal(lhs->values[i], rhs->values[i]).to_bool()) {
                    return 0;
                }
            }
            return 1;
        }
    };

    return std::visit(equal, lhs, rhs);
}

Value BinOpExecutor::NotEqual(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(!Equal(lhs, rhs).to_bool());
}

Value BinOpExecutor::Less(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(Compare(lhs, rhs) < 0);
}

Value BinOpExecutor::Greater(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(Compare(lhs, rhs) > 0);
}

Value BinOpExecutor::LessEqual(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(Compare(lhs, rhs) <= 0);
}

Value BinOpExecutor::GreaterEqual(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(Compare(lhs, rhs) >= 0);
}

Value BinOpExecutor::And(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(lhs.to_bool() && rhs.to_bool());
}

Value BinOpExecutor::Or(const Value& lhs, const Value& rhs) const {
    return static_cast<std::int64_t>(lhs.to_bool() || rhs.to_bool());
}

} // namespace sil
