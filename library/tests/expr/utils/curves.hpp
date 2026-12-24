#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"

#include <string>
#include <vector>

namespace biyos::test
{

struct Curve
{
    Operator op;
    Real exponent;
};

class Function
{
  public:
    explicit Function(const Curve &curve);

    Real at(Real x);

  private:
    Graph graph_;
    std::vector<Real> values_;
};

bool is_curve(Operator op);
std::vector<Operator> operators();
std::vector<Curve> curves();
std::string curve_text(const Curve &curve);

}
