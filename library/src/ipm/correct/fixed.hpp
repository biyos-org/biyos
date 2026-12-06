#pragma once

#include "core/numbers.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>

namespace biyos::ipm
{

class Fixed final : public Correction
{
  public:
    static constexpr Real kDelta = 1e-8;

    Delta first(Real mu) const noexcept override;
    std::optional<Delta> retry(const linalg::Report &report,
                               const linalg::Inertia &expected,
                               Real mu) noexcept override;
};

}
