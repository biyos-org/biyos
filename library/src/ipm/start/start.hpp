#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/kkt/kkt.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

class Start : public Brick
{
  public:
    static constexpr std::string_view kRole = "start";
    static constexpr Option kOption = Option::IpmStart;
    static constexpr Real kMagnitude = 1e-2;
    static constexpr Real kWidth = 1e-2;

    void prepare(const Form &form, const Blocks &blocks, Kkt &kkt, const Correction &correction);
    void point(const Form &form, std::span<const Real> start, Iterate &iterate, Timing timing);
    static void scatter(const Form &form, int seed, Iterate &iterate, Timing timing);
    std::vector<Index> complete(const Form &form,
                                const Blocks &blocks,
                                const Values &values,
                                Real mu,
                                Iterate &iterate,
                                Timing timing);

  protected:
    static void push(const Form &form, std::span<Real> x) noexcept;

  private:
    virtual void do_prepare(const Form &form,
                            const Blocks &blocks,
                            Kkt &kkt,
                            const Correction &correction);
    virtual void do_point(const Form &form, std::span<Real> x) const noexcept = 0;
    virtual void do_complete(const Form &form,
                             const Values &values,
                             Iterate &iterate,
                             Timing timing);
};

}
