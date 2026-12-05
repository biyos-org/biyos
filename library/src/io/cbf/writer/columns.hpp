#pragma once

#include "core/numbers.hpp"
#include "io/cbf/domains.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::cbf
{

inline constexpr Index kNone = -1;

struct Run
{
    Domain domain;
    Index size;
    Index cone;
};

struct Columns
{
    std::vector<Run> runs;
    std::vector<bool> conic;
};

void add_run(std::vector<Run> &runs, const Run &run);
Linear linear_of(const Variable &variable) noexcept;
Columns columns_of(const Model &model);

}
