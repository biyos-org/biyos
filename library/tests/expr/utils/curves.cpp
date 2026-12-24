#include "curves.hpp"

#include "core/numbers.hpp"
#include "expr/graph/node.hpp"
#include "operators.hpp"
#include "reference.hpp"
#include "sampling.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::Operator;
using biyos::Real;

constexpr std::array kExponents{-3.0, -2.0, -1.5, -1.0, -0.5, 0.0, 0.5, 1.0, 1.5, 2.0, 3.0, 4.0};
constexpr std::array kSignExponents{0.5, 1.0, 2.5};

}

biyos::test::Function::Function(const Curve &curve)
    : graph_(
          operator_graph(curve.op, {.constant = 0.0, .weights = {}, .exponent = curve.exponent})),
      values_(static_cast<std::size_t>(graph_.size()))
{
}

Real biyos::test::Function::at(Real x)
{
    evaluate(graph_, Point{x}, values_);
    return values_.back();
}

bool biyos::test::is_curve(Operator op)
{
    const Arity children = arity_of(op);
    const bool single = children.least == 1 && !children.listed && !children.conditions;
    return single && op != Operator::PiecewiseLinear;
}

std::vector<Operator> biyos::test::operators()
{
    std::vector<Operator> found;
    for (const int code : sampled_codes())
    {
        found.push_back(static_cast<Operator>(code));
    }
    return found;
}

std::vector<biyos::test::Curve> biyos::test::curves()
{
    std::vector<Curve> found;
    for (const Real exponent : kExponents)
    {
        found.push_back({Operator::ConstantPower, exponent});
    }
    for (const Real exponent : kSignExponents)
    {
        found.push_back({Operator::SignPower, exponent});
    }
    for (const Operator op : operators())
    {
        if (is_curve(op) && op != Operator::ConstantPower && op != Operator::SignPower)
        {
            found.push_back({op, 0.0});
        }
    }
    return found;
}

std::string biyos::test::curve_text(const Curve &curve)
{
    return "operator " + std::to_string(static_cast<int>(curve.op)) + " exponent " +
           text(curve.exponent);
}
