#pragma once

#include "core/numbers.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <optional>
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

}
