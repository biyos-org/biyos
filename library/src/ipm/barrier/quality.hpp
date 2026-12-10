#pragma once

#include "core/numbers.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/iterate.hpp"

#include <span>
#include <vector>

namespace biyos::ipm
{

class Quality final : public Adaptive
{
  public:
    static constexpr Index kGrid = 10;
    static constexpr Index kSteps = 10;
    static constexpr Real kFraction = 0.995;

    class Score
    {
      public:
        void prepare(const Blocks &blocks);
        void aim(const Subproblem &subproblem,
                 const Iterate &affine,
                 const Iterate &centred) noexcept;
        Real at(Real sigma) noexcept;

      private:
        const Blocks *blocks_ = nullptr;
        Subproblem subproblem_{};
        std::vector<Real> affine_du_;
        std::vector<Real> centred_du_;
        std::span<const Real> affine_dw_;
        std::span<const Real> centred_dw_;
        std::vector<Real> du_;
        std::vector<Real> dw_;
        std::vector<Real> u_;
        std::vector<Real> w_;
        std::vector<Real> gaps_;
    };

    explicit Quality(const Settings &settings);

    static Real search(Score &score, Range range) noexcept;

  private:
    void do_prepare(const Blocks &blocks) override;
    Real centering(Real average, const Subproblem &subproblem, Probe &probe) override;

    Score score_;
};

}
