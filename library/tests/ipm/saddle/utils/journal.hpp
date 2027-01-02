#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/restore/feasibility.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/step/step.hpp"

#include <optional>
#include <span>
#include <string>

namespace biyos::test
{

class Journal final : public ipm::Globalization
{
  public:
    explicit Journal(std::string &notes) : notes_(notes) {}

  private:
    void do_prepare(const ipm::Setup &) override {}
    std::optional<ipm::Accepted> do_accept(ipm::Trial &, ipm::Lengths lengths, Real) override
    {
        return ipm::Accepted{.lengths = lengths};
    }
    void do_augment(const ipm::Measures &) override { notes_ += "augment "; }
    void do_reset() noexcept override { notes_ += "reset "; }

    std::string &notes_;
};

class Diary final : public ipm::Restoration
{
  public:
    explicit Diary(std::string &notes) : notes_(notes) {}

  private:
    ipm::Problem *do_prepare(ipm::Form &form, Timing timing) override
    {
        return feasibility_.prepare(form, timing);
    }
    Real do_start(const ipm::Entry &entry, ipm::Iterate &inner) override
    {
        notes_ += "start ";
        return feasibility_.start(entry, inner);
    }
    void do_recover(const ipm::Iterate &inner,
                    std::span<Real> x,
                    std::span<Real> s,
                    Timing timing) override
    {
        feasibility_.recover(inner, x, s, timing);
    }
    void do_multipliers(const ipm::Iterate &inner, ipm::Iterate &outer) override
    {
        notes_ += "multipliers ";
        feasibility_.multipliers(inner, outer);
    }

    ipm::Feasibility feasibility_;
    std::string &notes_;
};

}
