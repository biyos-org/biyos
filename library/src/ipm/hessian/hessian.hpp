#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

class Hessian : public Brick
{
  public:
    static constexpr std::string_view kRole = "hessian";
    static constexpr Option kOption = Option::IpmHessian;

    void prepare(Form &form);
    std::optional<std::span<const Real>> evaluate(const Iterate &iterate,
                                                  const Values &values,
                                                  Timing timing);

  private:
    virtual void do_evaluate(Form &form,
                             const Iterate &iterate,
                             const Values &values,
                             std::span<const Real> weights,
                             std::span<Real> out,
                             Timing timing) = 0;

    Form *form_ = nullptr;
    std::vector<Real> weights_;
    std::vector<Real> out_;
};

}
