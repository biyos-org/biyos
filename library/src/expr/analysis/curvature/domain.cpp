#include "expr/analysis/curvature/domain.hpp"

#include "core/numbers.hpp"
#include "expr/analysis/curvature/outline.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos
{

namespace
{

bool divides(Interval denominator) noexcept
{
    return denominator.lower() > 0.0 || denominator.upper() < 0.0;
}

bool raises(Interval base, Interval exponent) noexcept
{
    if (is_point(exponent))
    {
        return outline_of(Operator::ConstantPower, exponent.lower()).defined(base);
    }
    return base.lower() > 0.0 || (base.lower() >= 0.0 && exponent.lower() >= 0.0);
}

bool applies(const Graph &graph, const Operands &operands, Offset node) noexcept
{
    const Operator op = graph.op(node);
    switch (op)
    {
    case Operator::Division:
        return divides(operands[1]);
    case Operator::Power:
        return raises(operands[0], operands[1]);
    case Operator::Negation:
    case Operator::ConstantPower:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Asin:
    case Operator::Acos:
    case Operator::Atan:
    case Operator::Sinh:
    case Operator::Cosh:
    case Operator::Tanh:
    case Operator::Asinh:
    case Operator::Acosh:
    case Operator::Atanh:
    case Operator::Entropy:
    case Operator::SignPower:
    case Operator::Erf:
        return outline_of(op, graph.constant(node)).defined(operands[0]);
    case Operator::Constant:
    case Operator::Variable:
    case Operator::Sum:
    case Operator::Product:
    case Operator::Max:
    case Operator::Min:
    case Operator::PiecewiseLinear:
    case Operator::Atan2:
    case Operator::LessEqual:
    case Operator::GreaterEqual:
    case Operator::Equal:
    case Operator::Less:
    case Operator::Greater:
    case Operator::NotEqual:
    case Operator::And:
    case Operator::Or:
    case Operator::Not:
    case Operator::If:
        break;
    }
    return true;
}

bool skips(Interval condition, std::size_t branch) noexcept
{
    return (branch == 1 && condition.upper() <= 0.0) || (branch == 2 && condition.lower() > 0.0);
}

bool receives(const Graph &graph,
              const Operands &operands,
              Offset node,
              const std::vector<bool> &defined)
{
    const bool branches = graph.op(node) == Operator::If;
    for (std::size_t k = 0; k < operands.size(); ++k)
    {
        const bool skipped = branches && skips(operands[0], k);
        if (!skipped && !defined[to_size(operands.children[k])])
        {
            return false;
        }
    }
    return true;
}

}

std::vector<bool> defined_nodes(const Graph &graph, std::span<const Interval> nodes)
{
    std::vector<bool> defined(to_size(graph.size()));
    for (Offset node = 0; node < graph.size(); ++node)
    {
        const Operands operands{.children = graph.children(node), .nodes = nodes};
        defined[to_size(node)] =
            receives(graph, operands, node, defined) && applies(graph, operands, node);
    }
    return defined;
}

}
