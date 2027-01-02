#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/newton/leeway.hpp"
#include "linalg/dense/inertia.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/refine/refine.hpp"

#include <optional>
#include <span>
#include <string_view>

namespace biyos::ipm
{

struct Delta
{
    Real w = 0.0;
    Real c = 0.0;
};

struct Accuracy
{
    Real backward = 0.0;
    bool inexact = false;
};

struct Newton
{
    Delta delta;
    linalg::Inertia inertia;
    std::optional<linalg::Refinement> refinement;
};

class Kkt : public Brick
{
  public:
    static constexpr std::string_view kRole = "kkt";
    static constexpr Option kOption = Option::IpmKkt;

    void prepare(const Form &form,
                 const Blocks &blocks,
                 linalg::LinearSolver &solver,
                 Timing timing,
                 const Deadline *deadline = nullptr);
    bool assemble(const Iterate &iterate,
                  const Values &values,
                  std::span<const Real> hessian,
                  Delta delta,
                  Delta kept,
                  Timing timing);
    const linalg::Report &factor(Timing timing);
    Newton solve(const Residuals &residuals, Real mu, Iterate &direction, Timing timing);
    Newton refine(const Residuals &residuals, Real mu, Iterate &direction, Timing timing);
    void invert(Iterate &direction, Timing timing);
    linalg::Inertia expected() const noexcept;
    Accuracy take_accuracy() noexcept;
    void remember() noexcept;
    void recall() noexcept;
    virtual bool definite() const noexcept;

  protected:
    explicit Kkt(Tolerances tolerances) noexcept;

  private:
    enum class Stage
    {
        Prepared,
        Assembled,
        Factored,
    };

    void aim(Delta kept);
    void tell(Delta kept) noexcept;
    void require(Stage stage, std::string_view operation, std::string_view after) const;
    const Leeway::Grant *leeway(const Residuals &residuals) noexcept;
    bool withdraws();
    void record(const std::optional<linalg::Refinement> &refinement) noexcept;

    virtual linalg::Inertia do_prepare(const Form &form,
                                       const Blocks &blocks,
                                       linalg::LinearSolver &solver,
                                       Timing timing) = 0;
    virtual std::span<const Real> do_assemble(const Iterate &iterate,
                                              const Values &values,
                                              std::span<const Real> hessian,
                                              Delta delta,
                                              Delta kept) = 0;
    virtual const linalg::Report &do_factor(linalg::LinearSolver &solver,
                                            std::span<const Real> matrix,
                                            Timing timing,
                                            const Deadline *deadline);
    virtual void do_aim(Delta kept) = 0;
    virtual bool convex() const noexcept;
    virtual std::optional<linalg::Refinement> do_solve(const Residuals &residuals,
                                                       const Leeway::Grant *leeway,
                                                       Real mu,
                                                       linalg::LinearSolver &solver,
                                                       Iterate &direction,
                                                       Timing timing) = 0;
    virtual std::optional<linalg::Refinement> do_refine(const Residuals &residuals,
                                                        const Leeway::Grant *leeway,
                                                        Real mu,
                                                        linalg::LinearSolver &solver,
                                                        Iterate &direction,
                                                        Timing timing) = 0;
    virtual void do_invert(linalg::LinearSolver &solver, Iterate &direction, Timing timing) = 0;

    Tolerances tolerances_;
    linalg::LinearSolver *solver_ = nullptr;
    const Deadline *deadline_ = nullptr;
    std::span<const Real> matrix_{};
    Stage stage_ = Stage::Prepared;
    linalg::Inertia expected_{};
    Delta retained_{};
    linalg::Target target_ = linalg::Target::Factored;
    std::optional<Leeway> leeway_;
    bool settling_ = false;
    bool bare_ = false;
    Newton newton_{};
    Accuracy accuracy_{};
    Accuracy former_{};
};

}
