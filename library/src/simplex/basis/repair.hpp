#pragma once

#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::simplex
{

struct Start
{
    std::span<const std::optional<basis::Status>> statuses;
    std::span<const Real> values = {};
};

struct Swap
{
    Index position;
    Index rejected;
    Index logical;
};

struct Padded
{
    linalg::Columns pattern;
    std::vector<Index> chosen;
};

Basis fitted(const Bounds &bounds, Index rows, const Start &start);
std::vector<Swap> repair(Basis &basis,
                         const linalg::Deficiency &deficiency,
                         const Bounds &bounds,
                         std::span<const Real> values);
Padded padded(const linalg::Columns &pattern, std::span<const Index> header);

}
