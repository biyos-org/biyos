#include "ipm/engine.hpp"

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
#include "ipm/correct/correct.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/hessian/hessian.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/start/start.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "ipm/utils/probe.hpp"
#include "ipm/utils/progress.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

using linalg::LinearSolver;
using stopping::Check;

struct Roles
{
    std::unique_ptr<LinearSolver> solver;
    std::unique_ptr<Start> start;
    std::unique_ptr<Hessian> hessian;
    std::unique_ptr<Kkt> kkt;
    std::unique_ptr<Correction> correction;
    std::unique_ptr<Barrier> barrier;
    std::unique_ptr<Step> step;
    std::unique_ptr<Globalization> globalization;
};

std::string zero_options(Band band)
{
    const std::string absolute(name_of(Option::ComplAbs));
    const std::string relative(name_of(Option::ComplRel));
    if (band.absolute > 0.0)
    {
        return relative;
    }
    if (band.relative > 0.0)
    {
        return absolute;
    }
    return absolute + " and " + relative;
}

Roles roles_of(const Registry &registry, const Lookup &lookup)
{
    return {.solver = registry.select<LinearSolver>(lookup),
            .start = registry.select<Start>(lookup),
            .hessian = registry.select<Hessian>(lookup),
            .kkt = registry.select<Kkt>(lookup),
            .correction = registry.select<Correction>(lookup),
            .barrier = registry.select<Barrier>(lookup),
            .step = registry.select<Step>(lookup),
            .globalization = registry.select<Globalization>(lookup)};
}

class Engine
{
  public:
    Engine(Form &form,
           const Registry &registry,
           const Lookup &lookup,
           Stopping preset,
           const Deadline &deadline,
           Timing timing);

    Outcome run(std::span<const Real> start);

  private:
    bool next(Index iteration);
    bool decided(Index iteration);
    void check(Index iteration);
    stopping::Measures measured(const stopping::Record &record) const;
    bool advanced();
    bool factored(std::span<const Real> hessian);
    void accept(bool singular, Delta delta);
    void note_shift(bool singular, Delta delta);
    void target();
    void follow(Shift shift);
    bool take_step();
    void widen();
    void fail(const std::string &text);
    Outcome outcome(Index iterations);

    Form &form_;
    const Deadline &deadline_;
    Timing timing_;
    Roles roles_;
    Blocks blocks_;
    Values values_;
    Iterate iterate_;
    Iterate direction_;
    Residuals residuals_;
    NewtonProbe probe_;
    Tolerances tolerances_;
    Violation violation_;
    Line line_;
    Recorder recorder_;
    Stopping preset_;
    stopping::Policy policy_;
    stopping::Measures measures_{};
    std::vector<Real> u_;
    const stopping::Report *report_ = nullptr;
    Progress progress_;
    bool trouble_ = false;
    bool shift_noted_ = false;
};

Engine::Engine(Form &form,
               const Registry &registry,
               const Lookup &lookup,
               Stopping preset,
               const Deadline &deadline,
               Timing timing)
    : form_(form), deadline_(deadline), timing_(timing), roles_(roles_of(registry, lookup)),
      blocks_(form), values_(form.values()), iterate_(form.counts(), blocks_.size()),
      direction_(form.counts(), blocks_.size()), residuals_(form.counts(), blocks_.size()),
      probe_({*roles_.kkt, *roles_.step},
             {iterate_, residuals_},
             form.counts(),
             blocks_.size(),
             timing),
      tolerances_(lookup), violation_(form, tolerances_),
      line_(form,
            blocks_,
            violation_,
            {values_, iterate_, direction_, residuals_},
            {*roles_.kkt, *roles_.step},
            timing),
      recorder_(form, blocks_), preset_(preset), policy_(registry, lookup, preset),
      u_(to_size(blocks_.size()))
{
    roles_.correction->prepare(roles_.solver->capabilities());
    roles_.hessian->prepare(form_);
    roles_.kkt->prepare(form_, blocks_, *roles_.solver, timing_);
    roles_.barrier->prepare(blocks_);
    roles_.step->prepare(blocks_);
    const Band band = tolerances_.complementarity();
    if (blocks_.size() > 0 && stopping::exact(band))
    {
        warn(timing_.stream,
             "the complementarity test cannot pass with " + zero_options(band) + " at zero");
    }
    roles_.globalization->prepare(lookup.get_int(Option::IterationLimit),
                                  Tolerances::violation_unit(violation_.weights()));
}

Outcome Engine::run(std::span<const Real> start)
{
    roles_.start->point(form_, start, iterate_, timing_);
    form_.evaluate(iterate_.x, values_, timing_);
    roles_.start->complete(form_, values_, iterate_, timing_);
    progress_.mu = roles_.barrier->start();
    progress_.mode = roles_.barrier->mode();
    Index iteration = 0;
    while (next(iteration))
    {
        ++iteration;
    }
    return outcome(iteration);
}

bool Engine::next(Index iteration)
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "iteration");
    return !decided(iteration) && advanced();
}

bool Engine::decided(Index iteration)
{
    check(iteration);
    announce(timing_.stream, progress_);
    if (const std::optional<std::string> fault = nonfinite(form_, values_))
    {
        fail(*fault);
        return true;
    }
    return report_->status != TerminationStatus::NotSolved;
}

void Engine::check(Index iteration)
{
    measure(form_, blocks_, values_, iterate_, progress_.mu, residuals_, timing_);
    stopping::Record record = recorder_.record(values_, iterate_, residuals_, timing_);
    record.iteration = iteration;
    record.deadline = &deadline_;
    report_ = &policy_.decide(record, timing_);
    measures_ = measured(record);
    progress_.iteration = iteration;
    progress_.objective = values_.objective;
    progress_.primal = linalg::infinity_norm(residuals_.primal);
    progress_.theta = violation_.norm(residuals_.primal);
    progress_.dual = *record.stationarity;
    progress_.complementarity = *record.complementarity;
}

stopping::Measures Engine::measured(const stopping::Record &record) const
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "measures");
    return stopping::measures(record, tolerances_, preset_);
}

bool Engine::advanced()
{
    const auto hessian = roles_.hessian->evaluate(iterate_, values_, timing_);
    if (!hessian)
    {
        fail("the Hessian is not finite");
        return false;
    }
    if (!factored(*hessian))
    {
        return false;
    }
    probe_.clear();
    target();
    direction_ = probe_.direction(progress_.mu);
    if (!all_finite(direction_))
    {
        fail("the Newton direction is not finite");
        return false;
    }
    if (!take_step())
    {
        fail("the line search found no acceptable step");
        return false;
    }
    follow(roles_.barrier->accepted(progress_.mu));
    return true;
}

bool Engine::factored(std::span<const Real> hessian)
{
    const linalg::Inertia expected = roles_.kkt->expected();
    progress_.factors = 0;
    Delta delta = roles_.correction->first(progress_.mu);
    bool singular = false;
    while (roles_.kkt->assemble(iterate_, values_, hessian, delta, timing_))
    {
        ++progress_.factors;
        const linalg::Report &report = roles_.kkt->factor(timing_);
        singular = singular || Correction::singular(report);
        if (roles_.correction->accepts(report, expected))
        {
            accept(singular, delta);
            return true;
        }
        const std::optional<Delta> retried =
            roles_.correction->retry(report, expected, progress_.mu);
        if (!retried)
        {
            fail("the KKT matrix has the wrong inertia");
            return false;
        }
        delta = *retried;
    }
    fail("the KKT matrix is not finite");
    return false;
}

void Engine::accept(bool singular, Delta delta)
{
    progress_.delta = delta.w;
    progress_.deltac = delta.c;
    note_shift(singular, delta);
}

void Engine::note_shift(bool singular, Delta delta)
{
    if (shift_noted_ || !singular || delta.c <= 0.0 || form_.counts().rows == 0)
    {
        return;
    }
    inform(timing_.stream, "the KKT matrix is singular, so its constraint block is shifted");
    shift_noted_ = true;
}

void Engine::target()
{
    const Check &stationarity = measures_.stationarity;
    const Check &complementarity = measures_.complementarity;
    blocks_.select(iterate_.x, iterate_.s, u_);
    const Subproblem subproblem{.u = u_,
                                .w = iterate_.w,
                                .stationarity = stationarity.value / stationarity.scale,
                                .primal = progress_.primal,
                                .scale = complementarity.scale,
                                .threshold = measures_.barrier,
                                .error = stopping::error_of(measures_)};
    follow(roles_.barrier->update(progress_.mu, subproblem, probe_, timing_));
    const Real average = blocks_.average(u_, iterate_.w);
    progress_.sigma = average > 0.0 ? progress_.mu / average : 0.0;
    progress_.clipped = roles_.barrier->clipped();
    progress_.mode = roles_.barrier->mode();
}

void Engine::follow(Shift shift)
{
    progress_.mu = shift.mu;
    if (shift.changed)
    {
        roles_.globalization->reset();
    }
}

bool Engine::take_step()
{
    const Lengths lengths = roles_.step->lengths(iterate_, direction_, progress_.mu, timing_);
    const std::optional<Accepted> accepted =
        roles_.globalization->accept(line_, lengths, progress_.mu, timing_);
    if (!accepted)
    {
        return false;
    }
    const Iterate &along = accepted->along_correction ? line_.correction() : direction_;
    move(iterate_, along, accepted->lengths.primal, accepted->lengths.dual);
    widen();
    roles_.step->reset(iterate_, progress_.mu, timing_);
    form_.evaluate(iterate_.x, values_, timing_);
    progress_.step = accepted->lengths.primal;
    progress_.zstep = accepted->lengths.dual;
    progress_.trials = accepted->trials;
    progress_.accept = accepted->kind;
    return true;
}

void Engine::widen()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "widen");
    blocks_.select(iterate_.x, iterate_.s, u_);
    progress_.moved = blocks_.widen(u_, Tolerances::gap_floor(progress_.mu));
}

void Engine::fail(const std::string &text)
{
    warn(timing_.stream, text);
    trouble_ = true;
}

Outcome Engine::outcome(Index iterations)
{
    Outcome outcome{.iterate = std::move(iterate_), .report = *report_, .iterations = iterations};
    if (trouble_)
    {
        outcome.report.status = TerminationStatus::NumericalTrouble;
        outcome.report.claim = Claim::None;
    }
    return outcome;
}

}

Outcome solve(Form &form,
              std::span<const Real> start,
              const Registry &registry,
              const Lookup &lookup,
              Stopping preset,
              const Deadline &deadline,
              Timing timing)
{
    const Timer timer(timing.stream, timing.tree, "ipm", "engine");
    Engine engine(form, registry, lookup, preset, deadline, timing);
    return engine.run(start);
}

}
