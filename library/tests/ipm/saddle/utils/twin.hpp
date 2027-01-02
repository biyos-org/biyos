#pragma once

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/correct/inertia.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <limits>
#include <optional>

namespace biyos::test
{

struct Notes
{
    bool mute = false;
    Index questions = 0;
    Index apart = 0;
    Index factors = 0;
};

class Twin final : public ipm::Correction
{
  public:
    explicit Twin(Notes &notes) noexcept : notes_(notes) {}

    ipm::Delta first(Real mu, Real rows) noexcept override
    {
        if (asked_ && notes_.mute)
        {
            return {.w = std::numeric_limits<Real>::quiet_NaN()};
        }
        const ipm::Delta delta = all_.first(mu, rows);
        return asked_ ? delta : same(delta, run_.first(mu, rows));
    }

    std::optional<ipm::Delta> retry(const linalg::Report &report,
                                    const linalg::Inertia &expected,
                                    Real mu) noexcept override
    {
        const std::optional<ipm::Delta> delta = all_.retry(report, expected, mu);
        return asked_ ? delta : same(delta, run_.retry(report, expected, mu));
    }

    std::optional<ipm::Delta> stronger(Real mu) noexcept override
    {
        const std::optional<ipm::Delta> delta = all_.stronger(mu);
        return asked_ ? delta : same(delta, run_.stronger(mu));
    }

    ipm::Delta retained(ipm::Delta delta) const noexcept override
    {
        ++notes_.factors;
        return all_.retained(delta);
    }

    void remember() noexcept override
    {
        ++notes_.questions;
        asked_ = true;
        all_.remember();
    }

    void recall() noexcept override
    {
        asked_ = false;
        all_.recall();
    }

  private:
    void do_prepare(const linalg::LinearSolver::Capabilities &capabilities, bool definite) override
    {
        all_.prepare(capabilities, definite);
        run_.prepare(capabilities, definite);
    }

    ipm::Delta same(const ipm::Delta &a, const ipm::Delta &b) noexcept
    {
        notes_.apart += identical(a.w, b.w) && identical(a.c, b.c) ? 0 : 1;
        return a;
    }

    std::optional<ipm::Delta> same(const std::optional<ipm::Delta> &a,
                                   const std::optional<ipm::Delta> &b) noexcept
    {
        same(a.value_or(ipm::Delta{}), b.value_or(ipm::Delta{}));
        return a;
    }

    Notes &notes_;
    ipm::Inertial all_;
    ipm::Inertial run_;
    bool asked_ = false;
};

}
