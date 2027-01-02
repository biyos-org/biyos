#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/response.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/residual/symmetric.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Loose
{
    std::span<const Real> rows;
    std::span<const Real> multipliers;
};

class Curvature
{
  public:
    static constexpr Index kSolves = 30;
    static constexpr Real kSettled = 1.1;

    Curvature(Form &form,
              const Blocks &blocks,
              const Iterate &iterate,
              Kkt &kkt,
              int seed,
              Timing timing);

    std::optional<Real> negative(std::span<const Real> hessian, const Loose &loose);
    const Iterate &direction() const noexcept;
    Real reach() const noexcept;

  private:
    void draw() noexcept;
    bool turn();
    std::optional<Noisy> lowest(const linalg::Symmetric &hessian);
    Noisy quotient(const linalg::Symmetric &hessian);
    Real spacing() const noexcept;
    Real bend(const Loose &loose);

    Form &form_;
    const Blocks &blocks_;
    const Iterate &iterate_;
    Kkt &kkt_;
    std::uint64_t seed_;
    Timing timing_;
    Response response_;
    Iterate direction_;
    std::vector<Real> sizes_;
    std::vector<Real> product_;
    std::vector<Real> u_;
    std::vector<Real> du_;
    std::vector<Real> x_;
    std::vector<Real> ahead_;
    std::vector<Real> behind_;
};

}
