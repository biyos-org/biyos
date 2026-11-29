#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <span>

namespace biyos::test
{

inline linalg::Scale unprepared(linalg::Scaling &scaling,
                                const linalg::Pattern &pattern,
                                std::span<const Real> values)
{
    Env env;
    TimingTree tree;
    return scaling.scale(pattern, values, {env.stream(), tree});
}

inline linalg::Scale unprepared(linalg::Scaling &scaling, const linalg::Matrix &matrix)
{
    return unprepared(scaling, matrix.pattern(), matrix.values());
}

inline linalg::Scale scaled(linalg::Scaling &scaling,
                            const linalg::Pattern &pattern,
                            std::span<const Real> values)
{
    scaling.prepare(pattern.size(), pattern.entries());
    return unprepared(scaling, pattern, values);
}

inline linalg::Scale scaled(linalg::Scaling &scaling, const linalg::Matrix &matrix)
{
    return scaled(scaling, matrix.pattern(), matrix.values());
}

inline linalg::Matrix small()
{
    return assemble(3,
                    {{.row = 0, .column = 0, .value = 4.0},
                     {.row = 1, .column = 0, .value = 2.0},
                     {.row = 1, .column = 1, .value = 16.0},
                     {.row = 2, .column = 2, .value = 0.25}});
}

inline bool same(std::span<const Real> a, std::span<const Real> b)
{
    return std::ranges::equal(a, b, identical);
}

}
