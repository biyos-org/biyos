#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/image.hpp"

#include <cstddef>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

class Constraints
{
  public:
    void prepare(const Form &form);
    void load(std::span<const Real> jacobian);

    const linalg::Columns &jacobian() const noexcept;
    std::span<const Index> members() const noexcept;
    std::span<const Real> values() const noexcept;

    void product(std::span<const Real> xs, std::span<Real> r) const noexcept;
    void transposed(std::span<const Real> lambda, std::span<Real> xs) const noexcept;
    void apply(std::span<const Real> x, const linalg::Image &y) const noexcept;

  private:
    std::size_t width() const noexcept;

    linalg::Columns jacobian_{0, {0}, {}};
    std::vector<Index> members_;
    std::vector<Real> values_;
};

}
