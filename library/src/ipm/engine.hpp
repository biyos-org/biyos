#pragma once

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/response.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/fallback.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/hessian/hessian.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/outcome.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/saddle/saddle.hpp"
#include "ipm/start/start.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/probe.hpp"
#include "ipm/utils/progress.hpp"
#include "ipm/utils/refusals.hpp"
#include "ipm/utils/rest.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"

#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::ipm
{

struct Roles
{
    std::unique_ptr<linalg::LinearSolver> solver;
    std::unique_ptr<Start> start;
    std::unique_ptr<Hessian> hessian;
    std::unique_ptr<Kkt> kkt;
    std::unique_ptr<Correction> correction;
    std::unique_ptr<Barrier> barrier;
    std::unique_ptr<Step> step;
    std::unique_ptr<Globalization> globalization;
    std::unique_ptr<Restoration> restore;
};

Roles roles_of(const Registry &registry, const Lookup &lookup, const Form &form, Timing timing);

struct Ruling
{
    bool accepted = false;
    bool excused = false;
    Real threshold = kInfinity;
};

class Exit
{
  public:
    Exit() = default;
    Exit(const Exit &) = delete;
    Exit &operator=(const Exit &) = delete;
    virtual ~Exit() = default;

    virtual Ruling judge(const Iterate &iterate) = 0;
    virtual Claim appraise(const Outcome &outcome);
    virtual bool refutes(const Iterate &point);
    virtual std::optional<Real> share(const Iterate &point);
    virtual Proof prove(const Iterate &iterate);
};

struct Span
{
    Index first = 0;
    Index last = (std::numeric_limits<Index>::max)();
};

struct Resumed
{
    Index last = 0;
    bool exited = false;
    bool descended = false;
    TerminationStatus status = TerminationStatus::NotSolved;
    Claim claim = Claim::None;
};

class Recovery;

class Engine
{
  public:
    Engine(Form &form,
           Roles roles,
           const Registry &registry,
           const Lookup &lookup,
           Stopping preset,
           std::span<const stopping::Slot> slots,
           const Deadline &deadline,
           Timing timing);
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;
    ~Engine();

    Outcome run(std::span<const Real> start, Index first, Exit *referee);
    Resumed resume(const Iterate &from, Real mu, Span span, Exit &exit);
    const Iterate &iterate() const noexcept;

  private:
    enum class Factoring
    {
        Done,
        Refused,
        Unsolved,
        Stopped,
        Failed
    };

    struct Former
    {
        std::vector<Real> lambda;
        std::vector<Real> w;
        bool held = false;
    };

    Problem *elastic();
    void place(std::span<const Real> start);
    void search(bool going);
    bool opened();
    bool next();
    bool decided();
    bool exited();
    bool refuses();
    bool proved();
    bool concluded();
    bool passed() const noexcept;
    bool closed(const stopping::Record &record) const noexcept;
    bool halted() const noexcept;
    Index last() const noexcept;
    bool expired() const noexcept;
    bool admitted();
    bool ended();
    bool reopened();
    Real gap_of(const stopping::Record &record) const;
    bool stands();
    void back();
    void narrow();
    bool answered();
    void compare();
    bool reached() const;
    bool matched();
    bool crossed();
    void improve();
    Outcome found() const;
    void fill(Outcome &outcome) const;
    void keep();
    bool suspect() const noexcept;
    std::optional<Outcome> doubted();
    Index patience() const noexcept;
    void stow(Outcome saddle);
    bool descended();
    bool refactored(std::span<const Real> hessian);
    void descend(const Accepted &accepted);
    void forget() noexcept;
    void prolong() noexcept;
    bool improved() noexcept;
    bool lower(Real missed, Real margin) const noexcept;
    bool yields(const Outcome &later, Claim claim) const noexcept;
    Outcome held();
    void sharpen();
    bool absorbs(const stopping::Products &missed) const;
    void tighten();
    void resettle();
    Real quota() const;
    void take_record();
    Claim appraised(const Outcome &outcome);
    void check();
    stopping::Measures measured() const;
    bool advanced();
    Real shift() const noexcept;
    bool ended(Factoring factoring);
    Factoring factored(std::span<const Real> hessian, Delta delta);
    Factoring judged(const linalg::Report &report, const linalg::Inertia &expected);
    bool searched(std::span<const Real> hessian);
    bool stepped();
    bool escaped(std::string_view text);
    bool directed();
    Factoring strengthened(std::span<const Real> hessian);
    void accept(bool singular, Delta delta);
    void note_exact();
    void note_shift(bool singular, Delta delta);
    Subproblem subproblem() const noexcept;
    void target();
    Real sigma() const noexcept;
    Shift floored(Shift shift) const noexcept;
    Real owed() const noexcept;
    void follow(Shift shift);
    void renew();
    void reweight();
    Standing standing();
    bool take_step();
    void moved(const Accepted &accepted, Index nonfinite);
    bool settled();
    void discount();
    bool lowered();
    bool rounded();
    bool loosened();
    bool confirmed();
    void hold();
    void revert();
    void recentre();
    void reprice();
    Real stationarity();
    bool restored(std::string_view text);
    Recovery *recovery();
    void leave();
    Real respond();
    void stopped(Claim claim);
    bool nearer();
    Real share_at(const Values &values, const Iterate &point);
    bool violated();
    bool feasible();
    void missed();
    bool reopens() const noexcept;
    void stuck(const std::string &text);
    void widen();
    void fail(const std::string &text);
    void restart(bool corrections);
    TerminationStatus status() const noexcept;
    Claim claim() const noexcept;
    Outcome outcome();

    Form &form_;
    const Deadline &deadline_;
    Timing timing_;
    Roles roles_;
    Blocks blocks_;
    Values values_;
    Iterate iterate_;
    Iterate direction_;
    Residuals residuals_;
    Residuals rounding_;
    NewtonProbe probe_;
    Tolerances tolerances_;
    Violation violation_;
    Line line_;
    Saddle saddle_;
    Recorder recorder_;
    const Registry &registry_;
    const Lookup &lookup_;
    Stopping preset_;
    stopping::Misses misses_ = stopping::Misses::Excused;
    stopping::Policy policy_;
    stopping::Record record_;
    stopping::Record whole_;
    Real least_ = kInfinity;
    Real margin_ = 0.0;
    Real allowed_ = 0.0;
    stopping::Measures measures_{};
    std::vector<Real> u_;
    std::vector<Real> du_;
    Former former_;
    Fallback fallback_;
    std::optional<Outcome> closer_;
    Rest rest_;
    Response response_;
    std::unique_ptr<Recovery> recovery_;
    const stopping::Report *report_ = nullptr;
    Progress progress_;
    Exit *exit_ = nullptr;
    Exit *referee_ = nullptr;
    Ruling ruling_;
    Real share_ = kInfinity;
    Refusals refusals_;
    std::string stuck_;
    Index iteration_ = 0;
    Index limit_ = 0;
    Index last_ = Span{}.last;
    Length row_length_;
    bool affine_;
    bool exited_ = false;
    bool descended_ = false;
    bool pursuing_ = false;
    bool definite_ = false;
    bool unsettled_ = false;
    bool refused_ = false;
    bool restored_ = false;
    bool trouble_ = false;
    bool infeasible_ = false;
    bool exact_noted_ = false;
    bool shift_noted_ = false;
};

}
