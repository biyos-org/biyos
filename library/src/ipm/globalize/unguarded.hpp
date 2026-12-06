#pragma once

#include "core/numbers.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <optional>

namespace biyos::ipm
{

class Unguarded final : public Globalization
{
  private:
    void do_prepare(Index iterations, Real unit) override;
    std::optional<Accepted> do_accept(Trial &trial, Lengths lengths, Real mu) override;
    void do_reset() noexcept override;
};

}
