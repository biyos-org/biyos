#include "model/evaluation/differences/patterns.hpp"

#include "core/numbers.hpp"
#include "model/evaluation/callbacks.hpp"
#include "model/evaluation/differences/groups.hpp"
#include "model/expressions/callbacks.hpp"

#include <cstddef>
#include <numeric>
#include <span>
#include <unordered_map>
#include <vector>

namespace biyos::differences
{

using evaluation::has;
using evaluation::Part;

namespace
{

std::vector<IndexPair> dense_jacobian(const Callback &callback, std::span<const Index> inputs)
{
    std::vector<IndexPair> pairs;
    pairs.reserve(callback.covered.size() * inputs.size());
    for (std::size_t k = 0; k < callback.covered.size(); ++k)
    {
        for (const Index variable : inputs)
        {
            pairs.push_back({.row = to_index(k), .column = variable});
        }
    }
    return pairs;
}

std::vector<IndexPair> dense_hessian(std::span<const Index> inputs)
{
    std::vector<IndexPair> pairs;
    pairs.reserve(inputs.size() * (inputs.size() + 1) / 2);
    for (std::size_t i = 0; i < inputs.size(); ++i)
    {
        for (std::size_t j = i; j < inputs.size(); ++j)
        {
            pairs.push_back({.row = inputs[i], .column = inputs[j]});
        }
    }
    return pairs;
}

std::vector<IndexPair> jacobian_of(const Callback &callback, std::span<const Index> inputs)
{
    if (callback.jacobian_pairs)
    {
        return *callback.jacobian_pairs;
    }
    if (has(callback, Part::Function))
    {
        return dense_jacobian(callback, inputs);
    }
    return {};
}

std::vector<IndexPair> hessian_of(const Callback &callback, std::span<const Index> inputs)
{
    if (callback.hessian_pairs)
    {
        return *callback.hessian_pairs;
    }
    if (has(callback, Part::Jacobian))
    {
        return dense_hessian(inputs);
    }
    return {};
}

class Numbering
{
  public:
    explicit Numbering(const Callback &callback) : dense_(callback.dense)
    {
        for (std::size_t j = 0; j < callback.variables.size(); ++j)
        {
            positions_.emplace(callback.variables[j], to_index(j));
        }
    }

    Index local(Index variable) const { return dense_ ? variable : positions_.at(variable); }

  private:
    bool dense_;
    std::unordered_map<Index, Index> positions_;
};

std::vector<IndexPair> local_jacobian(const Numbering &numbering, std::span<const IndexPair> pairs)
{
    std::vector<IndexPair> local;
    local.reserve(pairs.size());
    for (const IndexPair &pair : pairs)
    {
        local.push_back({.row = pair.row, .column = numbering.local(pair.column)});
    }
    return local;
}

std::vector<IndexPair> local_hessian(const Numbering &numbering, std::span<const IndexPair> pairs)
{
    std::vector<IndexPair> local;
    local.reserve(pairs.size());
    for (const IndexPair &pair : pairs)
    {
        local.push_back({.row = numbering.local(pair.row), .column = numbering.local(pair.column)});
    }
    return local;
}

}

std::vector<Index> inputs_of(const Callback &callback, Index variables)
{
    if (!callback.dense)
    {
        return callback.variables;
    }
    std::vector<Index> inputs(to_size(variables));
    std::iota(inputs.begin(), inputs.end(), 0);
    return inputs;
}

Pairs pairs_of(const Callback &callback, Index variables)
{
    const std::vector<Index> inputs = inputs_of(callback, variables);
    return {.jacobian = jacobian_of(callback, inputs), .hessian = hessian_of(callback, inputs)};
}

Plan plan_of(const Callback &callback, const Pairs &pairs, Index variables)
{
    const Numbering numbering(callback);
    const std::size_t inputs = callback.dense ? to_size(variables) : callback.variables.size();
    const std::vector<IndexPair> gradient = local_jacobian(numbering, pairs.jacobian);
    Plan plan{.gradient = {}, .jacobian = {}, .hessian = {}, .product = false};
    if (!has(callback, Part::Jacobian))
    {
        if (has(callback, Part::Function) && !pairs.jacobian.empty())
        {
            plan.jacobian = jacobian_groups(gradient, callback.covered.size(), inputs);
        }
        return plan;
    }
    plan.gradient = gradient;
    if (has(callback, Part::Hessian) || pairs.hessian.empty())
    {
        return plan;
    }
    plan.hessian = hessian_groups(local_hessian(numbering, pairs.hessian), inputs);
    plan.product = !has(callback, Part::Product);
    return plan;
}

}
