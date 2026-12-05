#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "systems.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace biyos::test
{

inline void unprepared(linalg::Scaling &scaling,
                       const linalg::Pattern &pattern,
                       std::span<const Real> values,
                       linalg::Scale &scale)
{
    Env env;
    TimingTree tree;
    scaling.scale(pattern, values, scale, {env.stream(), tree});
}

inline linalg::Scale unprepared(linalg::Scaling &scaling,
                                const linalg::Pattern &pattern,
                                std::span<const Real> values)
{
    linalg::Scale scale;
    unprepared(scaling, pattern, values, scale);
    return scale;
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

inline void scaled(linalg::Scaling &scaling, const linalg::Matrix &matrix, linalg::Scale &scale)
{
    scaling.prepare(matrix.pattern().size(), matrix.pattern().entries());
    unprepared(scaling, matrix.pattern(), matrix.values(), scale);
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

inline linalg::Matrix chain()
{
    return assemble(3,
                    {{.row = 0, .column = 0, .value = 0.0},
                     {.row = 1, .column = 0, .value = 1.0},
                     {.row = 1, .column = 1, .value = 0.0},
                     {.row = 2, .column = 1, .value = 100.0},
                     {.row = 2, .column = 2, .value = 0.0}});
}

inline std::vector<System> unbalanced()
{
    constexpr std::uint64_t kSeeds = 6;
    constexpr Index kCopies = 4;
    std::vector<System> made;
    for (std::uint64_t seed = 0; seed < kSeeds; ++seed)
    {
        for (const int spread : {kMild, kSpread})
        {
            made.push_back(badly_scaled(quasidefinite(seed, kSizes), seed, spread));
            made.push_back(badly_scaled(indefinite(seed, kSizes), seed, spread));
            made.push_back(badly_scaled(singular(seed, kSizes, kCopies), seed, spread));
        }
    }
    return made;
}

inline bool normal(Real factor)
{
    return std::isnormal(factor) && factor > 0.0;
}

inline bool same(std::span<const Real> a, std::span<const Real> b)
{
    return std::ranges::equal(a, b, identical);
}

inline std::unique_ptr<linalg::Scaling> selected(Env &env)
{
    return env.registry().select<linalg::Scaling>(Lookup(env.options()));
}

}
