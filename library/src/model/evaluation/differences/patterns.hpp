#pragma once

#include "core/numbers.hpp"
#include "model/evaluation/differences/groups.hpp"
#include "model/expressions/callbacks.hpp"

#include <optional>
#include <vector>

namespace biyos::differences
{

struct Pairs
{
    std::vector<IndexPair> jacobian;
    std::vector<IndexPair> hessian;
};

struct Plan
{
    std::vector<IndexPair> gradient;
    std::optional<Grouping> jacobian;
    std::optional<Grouping> hessian;
    bool product;
};

std::vector<Index> inputs_of(const Callback &callback, Index variables);
Pairs pairs_of(const Callback &callback, Index variables);
Plan plan_of(const Callback &callback, const Pairs &pairs, Index variables);

}
