#include "expr/forms/canonical.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/numeric/finite.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"
#include "core/text/text.hpp"
#include "expr/forms/factors.hpp"
#include "expr/forms/terms.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/identity.hpp"
#include "expr/graph/node.hpp"
#include "expr/graph/uses.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace biyos
{

namespace
{

constexpr Real kSquare = 2.0;
constexpr Real kUnit = 1.0;
constexpr std::size_t kDegree = 2;
constexpr Offset kNoFactor = -1;

struct Item
{
    Offset node;
    Real factor;
    bool root;
};

struct Monomial
{
    Real coefficient;
    bool fits;
    std::array<Index, kDegree> variables;
    std::size_t degree;
    Offset compound;
    std::size_t n_compounds;
};

void check_uses(const Uses &uses, Offset node)
{
    if (node >= uses.size())
    {
        const std::string reason = "parents are older than node " + text_of(node);
        throw Error(ErrorKind::InvalidArgument, "expression", reason);
    }
}

bool is_finite(Real value) noexcept
{
    return std::isfinite(value);
}

bool scales(const Graph &graph, Offset sum, Real factor) noexcept
{
    if (!is_finite(factor * graph.constant(sum)))
    {
        return false;
    }
    for (const Real weight : graph.coefficients(sum))
    {
        if (!product_fits(factor, weight))
        {
            return false;
        }
    }
    return true;
}

void add_constant(Real constant, Monomial &monomial)
{
    monomial.fits = monomial.fits && product_fits(monomial.coefficient, constant);
    monomial.coefficient *= constant;
}

void add_factor(const Graph &graph, Offset factor, Monomial &monomial)
{
    if (graph.op(factor) != Operator::Variable)
    {
        monomial.compound = factor;
        ++monomial.n_compounds;
        return;
    }
    if (monomial.degree < kDegree)
    {
        monomial.variables[monomial.degree] = graph.variable(factor);
    }
    ++monomial.degree;
}

Monomial monomial_of(const Graph &graph, Offset node, Real factor)
{
    Monomial monomial{
        .coefficient = factor,
        .fits = true,
        .variables = {},
        .degree = 0,
        .compound = kNoFactor,
        .n_compounds = 0,
    };
    const auto scale = [&monomial](Real constant) { add_constant(constant, monomial); };
    const auto take = [&](Offset child) { add_factor(graph, child, monomial); };
    visit_factors(graph, node, scale, take);
    return monomial;
}

Parts whole(Offset node)
{
    return {.constant = 0.0, .linear = {}, .quadratic = {}, .remainder = node};
}

class Walk
{
  public:
    Walk(const Graph &graph, const Uses &uses);

    void run(Offset node);
    bool moved() const noexcept;
    bool finite() const noexcept;
    Parts parts(Graph &graph);

  private:
    void visit(const Item &item);
    void open_constant(const Item &item);
    void open_sum(const Item &item);
    void open_negation(const Item &item);
    void open_product(const Item &item);
    void open_power(const Item &item);
    bool shared(const Item &item) const noexcept;
    void push(Offset node, Real factor);
    void add_monomial(const Monomial &monomial);
    void add_constant(Real value);
    void add_linear(Index variable, Real coefficient);
    void add_quadratic(Index first, Index second, Real coefficient);
    void keep(const Item &item);
    void close(const Item &item);
    Offset remainder(Graph &graph) const;

    const Graph &graph_;
    const Uses &uses_;
    std::vector<Item> stack_;
    Real constant_ = 0.0;
    std::vector<LinearTerm> linear_;
    std::vector<QuadraticTerm> quadratic_;
    std::vector<Offset> kept_;
    std::vector<Real> weights_;
    bool moved_ = false;
    bool closed_ = false;
};

Walk::Walk(const Graph &graph, const Uses &uses) : graph_(graph), uses_(uses) {}

void Walk::run(Offset node)
{
    stack_.push_back({.node = node, .factor = kUnit, .root = true});
    while (!stack_.empty())
    {
        const Item item = stack_.back();
        stack_.pop_back();
        visit(item);
    }
    add_alike(linear_);
    add_alike(quadratic_);
}

bool Walk::moved() const noexcept
{
    return moved_;
}

bool Walk::finite() const noexcept
{
    return is_finite(constant_) &&
           std::ranges::all_of(linear_, is_finite, &LinearTerm::coefficient) &&
           std::ranges::all_of(quadratic_, is_finite, &QuadraticTerm::coefficient);
}

Parts Walk::parts(Graph &graph)
{
    return {
        .constant = constant_,
        .linear = std::move(linear_),
        .quadratic = std::move(quadratic_),
        .remainder = remainder(graph),
    };
}

void Walk::visit(const Item &item)
{
    switch (graph_.op(item.node))
    {
    case Operator::Constant:
        open_constant(item);
        break;
    case Operator::Variable:
        add_linear(graph_.variable(item.node), item.factor);
        break;
    case Operator::Sum:
        open_sum(item);
        break;
    case Operator::Product:
        open_product(item);
        break;
    case Operator::Negation:
        open_negation(item);
        break;
    case Operator::ConstantPower:
        open_power(item);
        break;
    case Operator::Division:
    case Operator::Power:
    case Operator::Exp:
    case Operator::Log:
    case Operator::Sqrt:
    case Operator::Sin:
    case Operator::Cos:
    case Operator::Tan:
    case Operator::Abs:
    case Operator::Max:
    case Operator::Min:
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
        keep(item);
        break;
    }
}

void Walk::open_constant(const Item &item)
{
    const Real value = item.factor * graph_.constant(item.node);
    if (!is_finite(value))
    {
        close(item);
        return;
    }
    add_constant(value);
}

void Walk::open_sum(const Item &item)
{
    if (shared(item) || !scales(graph_, item.node, item.factor))
    {
        close(item);
        return;
    }
    const Real constant = graph_.constant(item.node);
    if (!is_zero(constant))
    {
        add_constant(item.factor * constant);
    }
    const auto children = graph_.children(item.node);
    const auto weights = graph_.coefficients(item.node);
    for (std::size_t k = children.size(); k > 0; --k)
    {
        push(children[k - 1], item.factor * weights[k - 1]);
    }
}

void Walk::open_negation(const Item &item)
{
    if (shared(item))
    {
        close(item);
        return;
    }
    push(graph_.children(item.node).front(), -item.factor);
}

void Walk::open_product(const Item &item)
{
    const Monomial monomial = monomial_of(graph_, item.node, item.factor);
    if (monomial.fits && monomial.n_compounds == 0 && monomial.degree <= kDegree)
    {
        add_monomial(monomial);
        return;
    }
    const bool lone = monomial.degree == 0 && monomial.n_compounds == 1;
    if (!lone)
    {
        keep(item);
        return;
    }
    if (!monomial.fits || shared(item))
    {
        close(item);
        return;
    }
    push(monomial.compound, monomial.coefficient);
}

void Walk::open_power(const Item &item)
{
    const Offset base = unwrapped(graph_, graph_.children(item.node).front());
    if (!identical(graph_.constant(item.node), kSquare) || graph_.op(base) != Operator::Variable)
    {
        keep(item);
        return;
    }
    const Index variable = graph_.variable(base);
    add_quadratic(variable, variable, item.factor);
}

bool Walk::shared(const Item &item) const noexcept
{
    return !item.root && uses_.shared(item.node);
}

void Walk::push(Offset node, Real factor)
{
    stack_.push_back({.node = unwrapped(graph_, node), .factor = factor, .root = false});
}

void Walk::add_monomial(const Monomial &monomial)
{
    if (monomial.degree == 0)
    {
        add_constant(monomial.coefficient);
        return;
    }
    if (monomial.degree == 1)
    {
        add_linear(monomial.variables[0], monomial.coefficient);
        return;
    }
    add_quadratic(monomial.variables[0], monomial.variables[1], monomial.coefficient);
}

void Walk::add_constant(Real value)
{
    constant_ += value;
    moved_ = true;
}

void Walk::add_linear(Index variable, Real coefficient)
{
    linear_.push_back({.variable = variable, .coefficient = coefficient});
    moved_ = true;
}

void Walk::add_quadratic(Index first, Index second, Real coefficient)
{
    quadratic_.push_back({.row = first, .column = second, .coefficient = coefficient});
    moved_ = true;
}

void Walk::keep(const Item &item)
{
    kept_.push_back(item.node);
    weights_.push_back(item.factor);
}

void Walk::close(const Item &item)
{
    keep(item);
    closed_ = true;
}

Offset Walk::remainder(Graph &graph) const
{
    if (kept_.empty())
    {
        return kNoRemainder;
    }
    if (kept_.size() == 1 && !closed_ && identical(weights_.front(), kUnit))
    {
        return kept_.front();
    }
    return graph.add_sum(0.0, kept_, weights_);
}

}

Parts split(Graph &graph, const Uses &uses, Offset node)
{
    check_child(node, graph.size());
    check_uses(uses, node);
    const Offset base = unwrapped(graph, node);
    Walk walk(graph, uses);
    walk.run(base);
    if (!walk.moved() || !walk.finite())
    {
        return whole(base);
    }
    return walk.parts(graph);
}

}
