#pragma once

#include "core/bricks/brick.hpp"
#include "core/options/options.hpp"
#include "ipm/kkt/kkt.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"

#include <optional>
#include <string_view>

namespace biyos::ipm
{

class Correction : public Brick
{
  public:
    static constexpr std::string_view kRole = "correct";
    static constexpr Option kOption = Option::IpmCorrect;

    virtual Delta first() const noexcept = 0;
    virtual std::optional<Delta> retry(const linalg::Report &report,
                                       const linalg::Inertia &expected) noexcept = 0;
};

}
