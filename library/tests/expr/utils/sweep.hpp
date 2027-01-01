#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/evaluation/derivatives/derivative.hpp"
#include "expr/evaluation/derivatives/reverse.hpp"
#include "expr/evaluation/derivatives/value.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/evaluation/hessian/motion.hpp"
#include "expr/evaluation/hessian/trace.hpp"
#include "expr/tape/tape.hpp"
#include "tolerances.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace biyos::test
{

constexpr Real kSide = 1e-7;
constexpr Real kStep = 1e-5;
constexpr Real kBound = 1e-6;

inline std::vector<Real> values_of(const Tape &tape, std::span<const Real> point)
{
    Workspace workspace(tape);
    std::vector<Real> values(static_cast<std::size_t>(tape.roots()));
    forward(tape, point, default_tolerances(), workspace, values);
    return values;
}

inline std::vector<Real> jacobian_of(const Tape &tape, std::span<const Real> point)
{
    Workspace workspace(tape);
    Adjoints adjoints(tape);
    std::vector<Real> values(static_cast<std::size_t>(tape.roots()));
    std::vector<Real> gradients(tape.pattern().variables.size());
    jacobian(tape, point, default_tolerances(), workspace, adjoints, values, gradients);
    return gradients;
}

inline std::vector<Real> gradient_of(const Tape &tape,
                                     std::span<const Real> point,
                                     std::span<const Real> weights)
{
    Workspace workspace(tape);
    Adjoints adjoints(tape);
    std::vector<Real> values(static_cast<std::size_t>(tape.roots()));
    std::vector<Real> gradient(point.size(), (std::numeric_limits<Real>::quiet_NaN)());
    const Tolerances tolerances = default_tolerances();
    weighted_gradient(tape, point, weights, tolerances, workspace, adjoints, values, gradient);
    return gradient;
}

inline std::vector<std::vector<Real>> differences(const Tape &tape,
                                                  std::vector<Real> point,
                                                  std::span<const Real> weights,
                                                  Real step)
{
    std::vector<std::vector<Real>> columns;
    for (std::size_t j = 0; j < point.size(); ++j)
    {
        const Real middle = point[j];
        const Real size = step * (std::max)(1.0, std::fabs(middle));
        point[j] = middle + size;
        const std::vector<Real> ahead = gradient_of(tape, point, weights);
        point[j] = middle - size;
        const std::vector<Real> behind = gradient_of(tape, point, weights);
        point[j] = middle;
        std::vector<Real> column(point.size());
        for (std::size_t i = 0; i < point.size(); ++i)
        {
            column[i] = (ahead[i] - behind[i]) / (2.0 * size);
        }
        columns.push_back(column);
    }
    return columns;
}

inline Real tolerance(Real difference)
{
    return kBound * (1.0 + std::fabs(difference));
}

inline bool converged(Real fine, Real coarse)
{
    return std::isfinite(fine) && std::fabs(fine - coarse) <= tolerance(fine);
}

inline std::vector<std::vector<Real>> columns_of(const Tape &tape,
                                                 Offset element,
                                                 std::span<const Real> point)
{
    const TraceSize longest = longest_of(tape);
    Tracer tracer(tape, longest);
    Motion motion(tracer.trace, longest, 1);
    trace_element(tape, element, point, default_tolerances(), tracer);
    const std::span<const Index> variables = variables_of(tape.pattern(), element);
    const std::size_t size = to_size(tape.variables());
    std::vector<std::vector<Real>> columns(size, std::vector<Real>(size, 0.0));
    for (std::size_t j = 0; j < variables.size(); ++j)
    {
        seed_tangent(j, 0, 1.0, motion);
        move_tangents(tracer.trace, 0, motion);
        for (std::size_t i = 0; i < variables.size(); ++i)
        {
            columns[to_size(variables[j])][to_size(variables[i])] = motion.adjoints[i];
        }
    }
    return columns;
}

}
