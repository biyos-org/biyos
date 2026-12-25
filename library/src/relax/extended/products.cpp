#include "relax/extended/products.hpp"

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/compact.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/sharing.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"
#include "relax/extended/scope.hpp"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace biyos::relax
{

namespace
{

struct Shared
{
    Graph graph;
    std::vector<Offset> roots;
};

void map_roots(std::vector<Offset> &roots, std::span<const Offset> map)
{
    for (Offset &root : roots)
    {
        root = root == kNoRoot ? kNoRoot : map[to_size(root)];
    }
}

Shared shared_of(const Model &model, std::span<const Index> functions)
{
    std::vector<Offset> roots(to_size(model.n_functions()), kNoRoot);
    for (const Index function : functions)
    {
        roots[to_size(function)] = model.roots(function, function + 1).front();
    }
    const Sharing sharing = share(model.graph());
    map_roots(roots, sharing.map);
    std::vector<Offset> held = roots;
    std::erase(held, kNoRoot);
    Compaction kept = compact(sharing.graph, held);
    map_roots(roots, kept.map);
    return {.graph = std::move(kept.graph), .roots = std::move(roots)};
}

std::vector<bool> outer_sums(const Graph &graph)
{
    std::vector<bool> outer;
    outer.reserve(to_size(graph.size()));
    for (Offset node = 0; node < graph.size(); ++node)
    {
        outer.push_back(graph.op(node) == Operator::Sum);
        for (const Offset child : graph.children(node))
        {
            outer[to_size(child)] = false;
        }
    }
    return outer;
}

}

Products::Products(const Model &model, std::span<const Index> functions, Columns &columns)
    : model_(model), columns_(columns)
{
    Shared shared = shared_of(model, functions);
    graph_ = std::move(shared.graph);
    roots_ = std::move(shared.roots);
    spread_ = outer_sums(graph_);
    terms_.resize(to_size(graph_.size()));
    for (Offset node = 0; node < graph_.size(); ++node)
    {
        if (!spread_[to_size(node)])
        {
            terms_[to_size(node)] = term_of(node);
        }
    }
}

std::vector<LinearTerm> Products::terms_of(Index function)
{
    std::vector<LinearTerm> terms{{.variable = kUnit, .coefficient = model_.constant(function)}};
    const std::span<const LinearTerm> linear = model_.linear_terms(function, function + 1);
    terms.insert(terms.end(), linear.begin(), linear.end());
    const Offset root = roots_[to_size(function)];
    if (root == kNoRoot)
    {
        return terms;
    }
    if (!spread_[to_size(root)])
    {
        terms.push_back(terms_[to_size(root)]);
        return terms;
    }
    const std::vector<LinearTerm> added = addends(root);
    terms.insert(terms.end(), added.begin(), added.end());
    return terms;
}

std::vector<LinearTerm> Products::addends(Offset sum)
{
    const std::span<const Offset> children = graph_.children(sum);
    const std::span<const Real> coefficients = graph_.coefficients(sum);
    std::vector<LinearTerm> terms{{.variable = kUnit, .coefficient = graph_.constant(sum)}};
    terms.reserve(children.size() + 1);
    for (std::size_t k = 0; k < children.size(); ++k)
    {
        terms.push_back(columns_.scaled(terms_[to_size(children[k])], coefficients[k]));
    }
    return terms;
}

LinearTerm Products::product(Offset node)
{
    Index column = kUnit;
    for (const Offset child : graph_.children(node))
    {
        column = columns_.product(column, terms_[to_size(child)].variable);
    }
    LinearTerm term{.variable = column, .coefficient = graph_.constant(node)};
    for (const Offset child : graph_.children(node))
    {
        term = columns_.scaled(term, terms_[to_size(child)].coefficient);
    }
    return term;
}

LinearTerm Products::square(Offset node)
{
    const LinearTerm base = terms_[to_size(graph_.children(node).front())];
    const LinearTerm term{.variable = columns_.product(base.variable, base.variable),
                          .coefficient = base.coefficient};
    return columns_.scaled(term, base.coefficient);
}

LinearTerm Products::term_of(Offset node)
{
    const Operator op = graph_.op(node);
    if (op == Operator::Constant)
    {
        return {.variable = kUnit, .coefficient = graph_.constant(node)};
    }
    if (op == Operator::Variable)
    {
        return {.variable = graph_.variable(node), .coefficient = 1.0};
    }
    if (op == Operator::Sum)
    {
        return columns_.named(columns_.gathered(addends(node)));
    }
    if (op == Operator::Negation)
    {
        return columns_.scaled(terms_[to_size(graph_.children(node).front())], -1.0);
    }
    if (is_identity(graph_, node))
    {
        return terms_[to_size(graph_.children(node).front())];
    }
    return op == Operator::Product ? product(node) : square(node);
}

}
