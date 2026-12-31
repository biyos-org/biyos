#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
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
    enum class Pricing
    {
        Full,
        Cut,
        Off
    };

    struct Reference
    {
        Measures measures;
        Noisy phi;
        Real slope = 0.0;
        Real length = 0.0;
        Real price = 0.0;
        Real rise = 0.0;
    };

    struct Series
    {
        std::optional<Corrected> taken;
        Index count = 0;
    };

    void do_prepare(const Setup &setup) override;
    std::optional<Accepted> do_accept(Trial &trial, Lengths lengths, Real mu) override;
    bool do_acceptable(const Measures &measures, Real mu) const noexcept override;
    void do_augment(const Measures &measures) override;
    void do_reset() noexcept override;

    void start(const Measures &first) noexcept;
    Real shortest(const Reference &now) const noexcept;
    static bool flat(const Reference &now) noexcept;
    std::optional<Acceptance> judge(const Reference &now,
                                    const Measures &next,
                                    Noisy phi,
                                    Real alpha,
                                    Real mu,
                                    Pricing pricing);
    bool sufficient(const Reference &now,
                    const Measures &next,
                    Noisy phi,
                    Real alpha,
                    Pricing pricing) const noexcept;
    bool covered(const Reference &now,
                 const Measures &next,
                 Real alpha,
                 Pricing pricing) const noexcept;
    static Real rise_of(const Reference &now, const Measures &next, Real alpha) noexcept;
    static Real part_of(const Reference &now, Real alpha) noexcept;
    bool charged(const Reference &now,
                 const Measures &next,
                 Real alpha,
                 Pricing pricing) const noexcept;
    static bool priced(const Reference &now,
                       const Measures &next,
                       Real alpha,
                       Pricing pricing) noexcept;
    Series second_order(Trial &trial, const Reference &now, Real alpha, Real mu) const;
    Accepted adopt(const Reference &now, const Corrected &point, Index trials, Real mu);
    Acceptance take(const Reference &now, const Measures &next, Noisy phi, Real alpha);
    Acceptance kind_of(const Reference &now, Noisy phi, Real alpha) const noexcept;
    bool silent(const Reference &now, const Measures &next, Noisy phi) const noexcept;
    bool admitted(const Measures &next, Noisy phi, Real mu) const noexcept;
    void insert(const Measures &corner);

    std::vector<Measures> corners_;
    Real unit_ = 1.0;
    Real scale_ = 1.0;
    Real theta_max_ = 0.0;
    Real theta_min_ = 0.0;
    bool corrections_ = true;
    bool started_ = false;
};

}
