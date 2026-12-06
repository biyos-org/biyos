#pragma once

#include "core/numbers.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

class Filter final : public Globalization
{
  public:
    std::span<const Measures> corners() const noexcept;

  private:
    struct Reference
    {
        Measures measures;
        Real phi = 0.0;
        Real slope = 0.0;
    };

    struct Series
    {
        std::optional<Corrected> taken;
        Index count = 0;
    };

    void do_prepare(Index iterations, Real unit) override;
    std::optional<Accepted> do_accept(Trial &trial, Lengths lengths, Real mu) override;
    void do_reset() noexcept override;

    void start(const Measures &first) noexcept;
    Real shortest(const Reference &now) const noexcept;
    bool acceptable(const Reference &now,
                    const Measures &next,
                    Real phi,
                    Real alpha,
                    Real mu) const noexcept;
    bool sufficient(const Reference &now,
                    const Measures &next,
                    Real phi,
                    Real alpha) const noexcept;
    Series second_order(Trial &trial, const Reference &now, Real alpha, Real mu) const;
    Accepted adopt(const Reference &now, const Corrected &point, Index trials, Real mu);
    Acceptance take(const Reference &now, Real phi, Real alpha);
    static Acceptance kind_of(const Reference &now, Real phi, Real alpha) noexcept;
    bool admitted(const Measures &next, Real phi, Real mu) const noexcept;
    void augment(const Measures &corner);

    std::vector<Measures> corners_;
    Real unit_ = 1.0;
    Real theta_max_ = 0.0;
    Real theta_min_ = 0.0;
    bool started_ = false;
};

}
