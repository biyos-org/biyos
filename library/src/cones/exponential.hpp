#pragma once

#include "cones/cone.hpp"
#include "core/numbers.hpp"

#include <array>
#include <span>

namespace biyos::cones
{

using Triple = std::array<Real, 3>;
using Matrix = std::array<Triple, 3>;

struct Frame
{
    Matrix primal;
    Matrix dual;
    Matrix back;
};

class Exponential final : public Cone
{
  public:
    Exponential(Index dimension, const Frame &frame) noexcept;

    Index degree() const noexcept override;
    bool interior(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    Real barrier(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    void gradient(std::span<const Real> u,
                  std::span<Real> g,
                  std::span<Real> scratch) const noexcept override;
    void hessian(std::span<const Real> u,
                 std::span<Real> h,
                 std::span<Real> scratch) const noexcept override;
    void inverse_hessian(std::span<const Real> u,
                         std::span<Real> h,
                         std::span<Real> scratch) const noexcept override;
    void axis(std::span<Real> e) const noexcept override;
    Real margin(std::span<const Real> u, std::span<Real> scratch) const noexcept override;
    void conjugate(std::span<const Real> w,
                   std::span<Real> u,
                   std::span<Real> scratch) const noexcept override;

  private:
    Real distance(std::span<const Real> u,
                  std::span<const Real> du,
                  std::span<Real> scratch) const noexcept override;

    Frame frame_;
};

inline constexpr Matrix kSame{
    Triple{1.0, 0.0, 0.0},
    Triple{0.0, 1.0, 0.0},
    Triple{0.0, 0.0, 1.0},
};

inline constexpr Matrix kToPrimal{
    Triple{1.0, 0.0, 0.0},
    Triple{0.0, 0.0, -1.0},
    Triple{0.0, -1.0, 1.0},
};

inline constexpr Matrix kToDual{
    Triple{1.0, 0.0, 0.0},
    Triple{0.0, -1.0, -1.0},
    Triple{0.0, -1.0, 0.0},
};

inline constexpr Frame kPrimalFrame{.primal = kSame, .dual = kToPrimal, .back = kSame};
inline constexpr Frame kDualFrame{.primal = kToPrimal, .dual = kSame, .back = kToDual};

}
