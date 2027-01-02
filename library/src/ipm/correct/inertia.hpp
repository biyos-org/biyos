#pragma once

#include "core/numbers.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>

namespace biyos::ipm
{

class Inertial final : public Correction
{
  public:
    static constexpr Real kFloor = 1e-20;
    static constexpr Real kStart = 1e-4;
    static constexpr Real kCeiling = 1e40;
    static constexpr Real kShift = 1e-8;
    static constexpr Real kFirstGrowth = 100.0;
    static constexpr Real kGrowth = 8.0;
    static constexpr Real kShrink = 1.0 / 3.0;
    static constexpr Real kShiftPower = 0.25;

    static Real shift(Real mu) noexcept;
    Delta first(Real mu, Real rows) noexcept override;
    std::optional<Delta> retry(const linalg::Report &report,
                               const linalg::Inertia &expected,
                               Real mu) noexcept override;
    std::optional<Delta> stronger(Real mu) noexcept override;
    Delta retained(Delta delta) const noexcept override;
    void remember() noexcept override;
    void recall() noexcept override;

  private:
    struct Memory
    {
        Real accepted = 0.0;
        std::optional<Delta> trial;
        bool dependent = false;
    };

    void do_prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite) override;
    std::optional<Delta> raised(bool suspect, Real mu) noexcept;
    Real next() const noexcept;
    Real kept() const noexcept;
    Real start() const noexcept;
    Real grown(Real w) const noexcept;

    Memory memory_;
    Memory former_;
    Real held_ = 0.0;
    bool definite_ = false;
    bool clearing_ = false;
};

}
