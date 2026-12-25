#pragma once

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/presolved.hpp"
#include "solver/result.hpp"

#include <span>
#include <vector>

namespace biyos::solver::nlp
{

void clamp_into(const ipm::Bounds &bounds, std::span<Real> x) noexcept;

class Expansion
{
  public:
    Expansion(const ipm::Form &form, Presolved &presolved);

    Point &point_of(const ipm::Iterate &iterate);
    Point &ray_of(const ipm::Iterate &iterate);

  private:
    Point &filled(std::span<const Real> slopes);

    const ipm::Form &form_;
    const Presolved &presolved_;
    ipm::Blocks blocks_;
    Lagrangian lagrangian_;
    Point point_;
    std::vector<stopping::Entry> rows_;
    std::vector<Real> lambda_;
    std::vector<Real> x_;
    std::vector<Real> s_;
};

}
