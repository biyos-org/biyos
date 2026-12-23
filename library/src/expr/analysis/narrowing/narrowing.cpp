#include "expr/analysis/narrowing/narrowing.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/text/text.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/narrowing/arithmetic.hpp"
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
    case Operator::ConstantPower:
    case Operator::Power:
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
    case Operator::Max:
        narrowing::maximum(image, pass.operands);
        break;
    case Operator::Min:
        narrowing::minimum(image, pass.operands);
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
