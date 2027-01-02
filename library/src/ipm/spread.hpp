#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/outcome.hpp"

#include <optional>
#include <vector>

namespace biyos::ipm
{

class Spread final : public Exit
{
  public:
    Spread(const Form &outer, const Form &wide, Exit *referee);

    Ruling judge(const Iterate &iterate) override;
    Claim appraise(const Outcome &outcome) override;
    bool refutes(const Iterate &point) override;
    std::optional<Real> share(const Iterate &point) override;
    const Iterate &narrowed(const Iterate &iterate) noexcept;

  private:
    std::vector<Index> slacks_;
    std::vector<Index> duals_;
    Iterate narrow_;
    Exit *referee_;
};

}
