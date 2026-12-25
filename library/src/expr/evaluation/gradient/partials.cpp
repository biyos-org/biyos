#include "expr/evaluation/gradient/partials.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/piecewise.hpp"
#include "expr/analysis/intervals/powers.hpp"
#include "expr/evaluation/derivatives/slopes.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/points.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>

namespace biyos
{

namespace
{

constexpr Interval kZero{0.0, 0.0};
constexpr Interval kOne{1.0, 1.0};
constexpr Interval kShare{0.0, 1.0};
constexpr Interval kSigns{-1.0, 1.0};

struct Site
{
    const Graph &graph;
    Offset node;
    Operands operands;
    Interval result;
};

bool holds_zero(Interval value) noexcept
{
    return value.lower() <= 0.0 && value.upper() >= 0.0;
}

Operator op_of(const Site &site) noexcept
{
    return site.graph.op(site.node);
}

void sum(const Site &site, std::span<Interval> partials) noexcept
{
    const std::span<const Real> coefficients = site.graph.coefficients(site.node);
    for (std::size_t k = 0; k < partials.size(); ++k)
    {
        partials[k] = Interval::point(coefficients[k]);
    }
}

void product(const Site &site, std::span<Interval> partials) noexcept
{
    Interval before = Interval::point(site.graph.constant(site.node));
    for (std::size_t k = 0; k < partials.size(); ++k)
    {
        partials[k] = before;
        before = before * site.operands[k];
    }
    Interval after = kOne;
    for (std::size_t k = partials.size(); k > 0; --k)
    {
        partials[k - 1] = partials[k - 1] * after;
        after = after * site.operands[k - 1];
    }
}

void quotient(const Site &site, std::span<Interval> partials) noexcept
{
    const Interval divisor = site.operands[1];
    partials[0] = reciprocal(divisor);
    partials[1] = -site.result / divisor;
}

Interval base_slope(const Site &site) noexcept
{
    const Interval base = site.operands[0];
    const Interval exponent = site.operands[1];
    if (is_point(exponent))
    {
        return slope_over(Operator::ConstantPower, exponent.lower(), base, site.result);
    }
    if (base.lower() <= 0.0 && exponent.lower() < 1.0)
    {
        return Interval::entire();
    }
    return exponent * power(base, exponent - kOne);
}

Interval exponent_slope(const Site &site) noexcept
{
    const Interval base = site.operands[0];
    const Interval exponent = site.operands[1];
    if (base.lower() > 0.0)
    {
        return site.result * log(base);
    }
    if (base.lower() >= 0.0 && exponent.lower() > 0.0)
    {
        return entropy(site.result) / exponent;
    }
    return Interval::entire();
}

void angle(const Site &site, std::span<Interval> partials) noexcept
{
    const Interval y = site.operands[0];
    const Interval x = site.operands[1];
    if (holds_zero(y) && x.lower() <= 0.0)
    {
        std::ranges::fill(partials, Interval::entire());
        return;
    }
    const Interval radius = hypot(x, y);
    partials[0] = x / radius / radius;
    partials[1] = -(y / radius) / radius;
}

bool may_win(const Site &site, Interval operand) noexcept
{
    return op_of(site) == Operator::Max ? operand.upper() >= site.result.lower()
                                        : operand.lower() <= site.result.upper();
}

void extreme(const Site &site, std::span<Interval> partials) noexcept
{
    std::ranges::fill(partials, kZero);
    std::size_t rivals = 0;
    std::size_t last = 0;
    for (std::size_t k = 0; k < partials.size(); ++k)
    {
        if (may_win(site, site.operands[k]))
        {
            partials[k] = kShare;
            last = k;
            ++rivals;
        }
    }
    if (rivals == 1)
    {
        partials[last] = kOne;
    }
}

Interval piecewise_slope(const Site &site) noexcept
{
    const Offset index = site.graph.piecewise_linear(site.node);
    const PiecewiseLinear pwl = site.graph.points().piecewise_linear(index);
    const Interval child = site.operands[0];
    const std::size_t first = segment_of(pwl.x, std::nextafter(child.lower(), -kInfinity));
    const std::size_t last = segment_of(pwl.x, child.upper());
    Interval slopes = slope(pwl, first);
    for (std::size_t segment = first + 1; segment <= last; ++segment)
    {
        slopes = hull(slopes, slope(pwl, segment));
    }
    return slopes;
}

Interval slope_of(const Site &site, Interval child, Interval result) noexcept
{
    return slope_over(op_of(site), site.graph.constant(site.node), child, result);
}

Interval plain_slope(const Site &site) noexcept
{
    return slope_of(site, site.operands[0], site.result);
}

Interval even_slope(const Site &site) noexcept
{
    return slope_of(site, abs(site.operands[0]), abs(site.result));
}

Interval abs_slope(const Site &site) noexcept
{
    return holds_zero(site.operands[0]) ? kSigns : plain_slope(site);
}

void branch(const Site &site, std::span<Interval> partials) noexcept
{
    const Interval condition = site.operands[0];
    if (condition.lower() <= 0.0 && condition.upper() > 0.0)
    {
        std::ranges::fill(partials, Interval::entire());
        return;
    }
    const bool taken = condition.lower() > 0.0;
    partials[0] = kZero;
    partials[1] = taken ? kOne : kZero;
    partials[2] = taken ? kZero : kOne;
}

void slopes_over(const Site &site, std::span<Interval> partials) noexcept
{
    switch (op_of(site))
    {
    case Operator::Constant:
    case Operator::Variable:
        return;
    case Operator::Sum:
        sum(site, partials);
        return;
    case Operator::Product:
        product(site, partials);
        return;
    case Operator::Division:
        quotient(site, partials);
        return;
    case Operator::Power:
        partials[0] = base_slope(site);
        partials[1] = exponent_slope(site);
        return;
    case Operator::Atan2:
        angle(site, partials);
        return;
    case Operator::Max:
    case Operator::Min:
        extreme(site, partials);
        return;
    case Operator::PiecewiseLinear:
        partials[0] = piecewise_slope(site);
        return;
    case Operator::Abs:
        partials[0] = abs_slope(site);
        return;
    case Operator::Tan:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Atanh:
    case Operator::Erf:
        partials[0] = even_slope(site);
        return;
    case Operator::Negation:
    case Operator::ConstantPower:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Entropy:
    case Operator::SignPower:
        partials[0] = plain_slope(site);
        return;
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
        std::ranges::fill(partials, is_point(site.result) ? kZero : Interval::entire());
        return;
    case Operator::If:
        branch(site, partials);
        return;
    }
}

}

std::span<const Interval> partials_over(const Graph &graph,
                                        Offset node,
                                        std::span<const Interval> nodes,
                                        std::span<Interval> workspace) noexcept
{
    const Site site{
        .graph = graph,
        .node = node,
        .operands = {.children = graph.children(node), .nodes = nodes},
        .result = nodes[to_size(node)],
    };
    const std::span<Interval> partials = workspace.first(site.operands.size());
    slopes_over(site, partials);
    return partials;
}

}
