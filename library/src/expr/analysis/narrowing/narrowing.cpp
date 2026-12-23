#include "expr/analysis/narrowing/narrowing.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/text/text.hpp"
#include "expr/analysis/intervals/elementary.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/logic.hpp"
#include "expr/analysis/intervals/periodic.hpp"
#include "expr/analysis/narrowing/arithmetic.hpp"
#include "expr/analysis/narrowing/elementary.hpp"
#include "expr/analysis/narrowing/logic.hpp"
#include "expr/analysis/narrowing/periodic.hpp"
#include "expr/analysis/narrowing/piecewise.hpp"
#include "expr/analysis/narrowing/powers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>

namespace biyos
{

namespace
{

constexpr std::size_t kSpans = 2;

struct Pass
{
    const Graph &graph;
    Offset node;
    const Tolerances &tolerances;
    Interval image;
    std::span<Interval> operands;
    std::span<Interval> suffixes;
};

[[noreturn]] void refuse(std::string object, std::string reason)
{
    throw Error(ErrorKind::InvalidArgument, std::move(object), std::move(reason));
}

void check_sizes(const Graph &graph,
                 Offset node,
                 std::span<const Interval> nodes,
                 std::span<const Interval> workspace)
{
    if (to_offset(nodes.size()) != graph.size())
    {
        const std::string size = text_of(to_offset(nodes.size()));
        const std::string n = text_of(graph.size());
        refuse("nodes", "size " + size + ", not the node count " + n);
    }
    if (node < 0 || node >= graph.size())
    {
        const std::string n = text_of(graph.size());
        refuse("node", text_of(node) + " is not below the node count " + n);
    }
    const std::size_t needed = kSpans * graph.children(node).size();
    if (workspace.size() < needed)
    {
        const std::string size = text_of(to_offset(workspace.size()));
        refuse("workspace", "size " + size + ", below " + text_of(to_offset(needed)));
    }
}

void compared(const Pass &pass, Comparison compare) noexcept
{
    narrowing::comparison(pass.image, pass.tolerances, compare, pass.operands);
}

Interval piecewise_of(const Pass &pass, Interval child) noexcept
{
    const Offset pwl = pass.graph.piecewise_linear(pass.node);
    return narrowing::piecewise(pass.image, pass.graph.points().piecewise_linear(pwl), child);
}

void narrow_operands(const Pass &pass) noexcept
{
    const Interval image = pass.image;
    const Real constant = pass.graph.constant(pass.node);
    const narrowing::Terms terms{.values = pass.operands, .suffixes = pass.suffixes};
    Interval &child = pass.operands[0];
    switch (pass.graph.op(pass.node))
    {
    case Operator::Constant:
    case Operator::Variable:
        break;
    case Operator::Sum:
        narrowing::sum(image, constant, pass.graph.coefficients(pass.node), terms);
        break;
    case Operator::Product:
        narrowing::product(image, constant, terms);
        break;
    case Operator::Negation:
        child = meet(child, -image);
        break;
    case Operator::Division:
        narrowing::quotient(image, pass.operands);
        break;
    case Operator::ConstantPower:
        child = narrowing::constant_power(image, constant, child);
        break;
    case Operator::Power:
        narrowing::power(image, pass.operands);
        break;
    case Operator::Exp:
        child = narrowing::inverted(image, child, exp, log);
        break;
    case Operator::Log:
        child = narrowing::inverted(image, child, log, exp);
        break;
    case Operator::Sqrt:
        child = narrowing::inverted(image, child, sqrt, narrowing::square);
        break;
    case Operator::Sin:
        child = narrowing::sine(image, child);
        break;
    case Operator::Cos:
        child = narrowing::cosine(image, child);
        break;
    case Operator::Tan:
        child = narrowing::tangent(image, child);
        break;
    case Operator::Abs:
        child = narrowing::mirrored(image, child, abs, abs);
        break;
    case Operator::Max:
        narrowing::maximum(image, pass.operands);
        break;
    case Operator::Min:
        narrowing::minimum(image, pass.operands);
        break;
    case Operator::Asin:
        child = narrowing::inverted(image, child, asin, sin);
        break;
    case Operator::Acos:
        child = narrowing::inverted(image, child, acos, cos);
        break;
    case Operator::Atan:
        child = narrowing::inverted(image, child, atan, narrowing::principal_tangent);
        break;
    case Operator::Sinh:
        child = narrowing::inverted(image, child, sinh, asinh);
        break;
    case Operator::Cosh:
        child = narrowing::mirrored(image, child, cosh, acosh);
        break;
    case Operator::Tanh:
        child = narrowing::inverted(image, child, tanh, atanh);
        break;
    case Operator::Asinh:
        child = narrowing::inverted(image, child, asinh, sinh);
        break;
    case Operator::Acosh:
        child = narrowing::inverted(image, child, acosh, cosh);
        break;
    case Operator::Atanh:
        child = narrowing::inverted(image, child, atanh, tanh);
        break;
    case Operator::Entropy:
        child = narrowing::bisected(image, child, entropy);
        break;
    case Operator::SignPower:
        child = narrowing::sign_power(image, constant, child);
        break;
    case Operator::Erf:
        child = narrowing::bisected(image, child, erf);
        break;
    case Operator::PiecewiseLinear:
        child = piecewise_of(pass, child);
        break;
    case Operator::Atan2:
        narrowing::angle(image, pass.operands);
        break;
    case Operator::LessEqual:
        compared(pass, less_equal);
        break;
    case Operator::GreaterEqual:
        compared(pass, greater_equal);
        break;
    case Operator::Equal:
        compared(pass, equal);
        break;
    case Operator::Less:
        compared(pass, less);
        break;
    case Operator::Greater:
        compared(pass, greater);
        break;
    case Operator::NotEqual:
        compared(pass, not_equal);
        break;
    case Operator::And:
        narrowing::minimum(narrowing::decision(image), pass.operands);
        break;
    case Operator::Or:
        narrowing::maximum(narrowing::decision(image), pass.operands);
        break;
    case Operator::Not:
        child = meet(child, complement(narrowing::decision(image)));
        break;
    case Operator::If:
        narrowing::branches(image, pass.operands);
        break;
    }
}

}

std::size_t narrowing_space(const Graph &graph) noexcept
{
    std::size_t widest = 0;
    for (Offset node = 0; node < graph.size(); ++node)
    {
        widest = (std::max)(widest, graph.children(node).size());
    }
    return kSpans * widest;
}

void narrow_children(const Graph &graph,
                     Offset node,
                     const Tolerances &tolerances,
                     std::span<Interval> nodes,
                     std::span<Interval> workspace)
{
    check_sizes(graph, node, nodes, workspace);
    const std::span<const Offset> children = graph.children(node);
    if (children.empty())
    {
        return;
    }
    const Pass pass{
        .graph = graph,
        .node = node,
        .tolerances = tolerances,
        .image = nodes[to_size(node)],
        .operands = workspace.first(children.size()),
        .suffixes = workspace.subspan(children.size(), children.size()),
    };
    for (std::size_t k = 0; k < children.size(); ++k)
    {
        pass.operands[k] = nodes[to_size(children[k])];
    }
    narrow_operands(pass);
    for (std::size_t k = 0; k < children.size(); ++k)
    {
        Interval &child = nodes[to_size(children[k])];
        child = meet(child, pass.operands[k]);
    }
}

}
