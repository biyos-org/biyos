#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

class Slacks
{
  public:
    void prepare(const Form &form, const linalg::Pattern &pattern);
    void load(std::span<const Real> matrix);
    void recover(std::span<const Real> b, std::span<Real> y);

  private:
    struct Term
    {
        std::size_t slack;
        std::size_t column;
        std::size_t slot;
    };

    void gather(const linalg::Pattern &pattern);

    std::size_t first_ = 0;
    std::vector<std::size_t> multipliers_;
    std::vector<Term> terms_;
    std::vector<Real> values_;
    std::vector<Real> sums_;
    std::vector<Real> steps_;
};

}
