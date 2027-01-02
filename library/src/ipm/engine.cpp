#include "ipm/engine.hpp"

#include "core/bricks/registry.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/larger.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/barrier/barrier.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/block/response.hpp"
#include "ipm/choice.hpp"
#include "ipm/correct/correct.hpp"
#include "ipm/fallback.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/hessian/hessian.hpp"
#include "ipm/kkt/kkt.hpp"
#include "ipm/newton/leeway.hpp"
#include "ipm/outcome.hpp"
#include "ipm/recovery.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/saddle/saddle.hpp"
#include "ipm/start/start.hpp"
#include "ipm/step/step.hpp"
#include "ipm/utils/nonfinite.hpp"
#include "ipm/utils/probe.hpp"
#include "ipm/utils/progress.hpp"
#include "ipm/utils/rest.hpp"
#include "ipm/utils/trial.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/vector/norm.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

using linalg::LinearSolver;
using stopping::Check;
using stopping::Misses;

constexpr Real kAbsorbed = 0.5;
constexpr std::size_t kSpans = 256;
constexpr std::string_view kUnsolved = "the Newton direction is not finite";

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

stopping::Record without_misses(stopping::Record record) noexcept
{
    record.missed = {};
    return record;
}

}

Claim Exit::appraise(const Outcome &outcome)
{
    return outcome.report.claim;
}

bool Exit::refutes(const Iterate &)
{
    return false;
}

std::optional<Real> Exit::share(const Iterate &)
{
    return std::nullopt;
}

Proof Exit::prove(const Iterate &)
{
    return Proof::Local;
}

Roles roles_of(const Registry &registry, const Lookup &lookup, const Form &form, Timing timing)
{
    return {.solver = registry.select<LinearSolver>(lookup),
            .start = registry.select<Start>(lookup),
            .hessian = registry.select<Hessian>(lookup),
            .kkt = registry.make<Kkt>(kkt_of(registry, lookup, form, timing), lookup),
            .correction = registry.select<Correction>(lookup),
            .barrier = registry.select<Barrier>(lookup),
            .step = registry.select<Step>(lookup),
            .globalization = registry.select<Globalization>(lookup),
            .restore = registry.select<Restoration>(lookup)};
}

Engine::Engine(Form &form,
               Roles roles,
               const Registry &registry,
               const Lookup &lookup,
               Stopping preset,
               std::span<const stopping::Slot> slots,
               const Deadline &deadline,
               Timing timing)
    : form_(form), deadline_(deadline), timing_(timing), roles_(std::move(roles)), blocks_(form),
      values_(form.values()), iterate_(form.counts(), blocks_.size()),
      direction_(form.counts(), blocks_.size()), residuals_(form.counts(), blocks_.size()),
      rounding_(residuals_), probe_({*roles_.kkt, *roles_.step},
                                    {iterate_, residuals_},
                                    form.counts(),
                                    blocks_.size(),
                                    timing),
      tolerances_(lookup), violation_(form, tolerances_),
      line_(form,
            blocks_,
            violation_,
            tolerances_,
            {values_, iterate_, direction_, residuals_},
            {*roles_.kkt, *roles_.step},
            timing),
      saddle_({form, blocks_, iterate_, *roles_.kkt, lookup.get_int(Option::Seed), timing},
              line_,
              *roles_.step,
              iterate_,
              timing),
      recorder_(form, blocks_, tolerances_), registry_(registry), lookup_(lookup), preset_(preset),
      policy_(registry, lookup, slots), u_(to_size(blocks_.size())), du_(u_.size()),
      former_{.lambda = std::vector<Real>(iterate_.lambda.size()),
              .w = std::vector<Real>(u_.size())},
      response_(blocks_), limit_(lookup.get_int(Option::IterationLimit)),
      row_length_(row_length(form.linear())), affine_(form.affine())
{
    timing_.tree.reserve(timing_.tree.nodes().size() + kSpans);
    roles_.correction->prepare(roles_.solver->capabilities(), roles_.kkt->definite());
    roles_.hessian->prepare(form_);
    roles_.kkt->prepare(form_, blocks_, *roles_.solver, timing_, &deadline_);
    roles_.start->prepare(form_, blocks_, *roles_.kkt, *roles_.correction);
    roles_.barrier->prepare(blocks_);
    roles_.step->prepare(blocks_);
    restart(true);
}

Engine::~Engine() = default;

Outcome Engine::run(std::span<const Real> start, Index first, Exit *referee)
{
    referee_ = referee;
    note_exact();
    place(start);
    progress_.mu = roles_.barrier->start();
    const std::vector<Index> given =
        roles_.start->complete(form_, blocks_, values_, progress_.mu, iterate_, timing_);
    roles_.step->reset(iterate_, given, progress_.mu, timing_);
    progress_.mode = roles_.barrier->mode();
    iteration_ = first;
    search(next());
    while (std::optional<Outcome> saddle = doubted())
    {
        if (!descended())
        {
            break;
        }
        stow(*std::move(saddle));
        search(true);
    }
    if (reopened())
    {
        narrow();
        search(advanced());
    }
    return outcome();
}

void Engine::search(bool going)
{
    while (going)
    {
        ++iteration_;
        going = next();
    }
}

Resumed Engine::resume(const Iterate &from, Real mu, Span span, Exit &exit)
{
    note_exact();
    iterate_.x = from.x;
    iterate_.s = from.s;
    iterate_.lambda = from.lambda;
    iterate_.w = from.w;
    blocks_.loosen(form_);
    form_.evaluate(iterate_.x, values_, timing_);
    roles_.barrier->reset();
    progress_.mu = mu;
    progress_.mode = roles_.barrier->mode();
    restart(false);
    trouble_ = false;
    refusals_.clear();
    exit_ = &exit;
    exited_ = false;
    if (!descended_)
    {
        saddle_.clear();
    }
    iteration_ = span.first;
    last_ = span.last;
    search(opened());
    descended_ = suspect() && !exit.refutes(iterate_) && descended();
    exit_ = nullptr;
    return {.last = iteration_,
            .exited = exited_,
            .descended = descended_,
            .status = status(),
            .claim = claim()};
}

const Iterate &Engine::iterate() const noexcept
{
    return iterate_;
}

Problem *Engine::elastic()
{
    return deadline_.reached() ? nullptr : roles_.restore->prepare(form_, timing_);
}

void Engine::place(std::span<const Real> start)
{
    roles_.start->point(form_, start, iterate_, timing_);
    form_.evaluate(iterate_.x, values_, timing_);
    if (!nonfinite(form_, values_))
    {
        return;
    }
    inform(timing_.stream, "the model is not smooth at the start, so the start moves");
    Start::scatter(form_, lookup_.get_int(Option::Seed), iterate_, timing_);
    form_.evaluate(iterate_.x, values_, timing_);
}

bool Engine::opened()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "iteration");
    check();
    return !concluded() && advanced();
}

bool Engine::next()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "iteration");
    return !decided() && advanced();
}

bool Engine::decided()
{
    reweight();
    check();
    progress_.accuracy = roles_.kkt->take_accuracy();
    announce(timing_.stream, progress_);
    if (const std::optional<std::string> fault = nonfinite(form_, values_))
    {
        fail(*fault);
        return true;
    }
    return exited() || concluded();
}

bool Engine::exited()
{
    exited_ = exit_ != nullptr && exit_->judge(iterate_).accepted;
    refused_ = refused_ && !exited_;
    return exited_;
}

bool Engine::admitted()
{
    ruling_ = referee_ == nullptr ? Ruling{.accepted = true} : referee_->judge(iterate_);
    return ruling_.accepted || (misses_ == Misses::Excused && ruling_.excused);
}

bool Engine::refuses()
{
    if (report_->claim == Claim::None || stopping::detection_of(*report_) != nullptr)
    {
        return false;
    }
    return exit_ == nullptr ? !admitted() : !proved();
}

bool Engine::proved()
{
    if (exit_->prove(iterate_) != Proof::Open)
    {
        return true;
    }
    const Refusal refusal{.measures = line_.lagrangian(), .shift = progress_.delta};
    if (!refusals_.yield(refusal, progress_.mu))
    {
        fail("the violation stops falling before a stationary point");
    }
    return false;
}

bool Engine::concluded()
{
    refused_ = refuses();
    if (trouble_)
    {
        return true;
    }
    if (refused_ && exit_ != nullptr)
    {
        reweight();
        check();
    }
    return misses_ == Misses::Counted ? answered() : ended();
}

bool Engine::ended()
{
    prolong();
    if (!passed())
    {
        return expired();
    }
    if (closed(record_))
    {
        return true;
    }
    if (!pursuing_)
    {
        keep();
    }
    return expired();
}

bool Engine::reopened()
{
    const bool closing = reached();
    const bool kept = fallback_.held() && !improved();
    const bool open = closing ? !stands() : kept;
    if (!open || halted())
    {
        return false;
    }
    Outcome today = found();
    const Claim claim = closing ? appraised(today) : Claim::None;
    const bool here = closing && yields(today, claim);
    if (!here && fallback_.refuted())
    {
        return false;
    }
    least_ = gap_of(whole_);
    if (fallback_.held() && (pursuing_ || !here))
    {
        back();
    }
    if (here)
    {
        fallback_.hold(std::move(today), claim, patience());
        return true;
    }
    least_ = gap_of(whole_);
    fallback_.reopen(patience());
    return passed() && !stands();
}

Real Engine::gap_of(const stopping::Record &record) const
{
    return stopping::gap_of(record, tolerances_).value;
}

bool Engine::stands()
{
    const bool met = closed(record_) ? closed(whole_) : absorbs(whole_.missed);
    return met && ruling_.accepted && policy_.holds(whole_);
}

void Engine::back()
{
    iterate_ = fallback_.iterate();
    definite_ = fallback_.definite();
    trouble_ = false;
    infeasible_ = false;
    stuck_.clear();
    resettle();
    check();
    refused_ = refuses();
}

void Engine::narrow()
{
    misses_ = Misses::Counted;
    closer_ = found();
    share_ = kInfinity;
    unsettled_ = true;
    record_ = whole_;
    sharpen();
    tighten();
}

bool Engine::answered()
{
    compare();
    if (reached() && matched())
    {
        return true;
    }
    if (crossed())
    {
        improve();
        tighten();
    }
    return expired();
}

void Engine::compare()
{
    if (!fallback_.excused() || measures_.feasibility.verdict != stopping::Verdict::Passed)
    {
        return;
    }
    if (absorbs(recorder_.priced(fallback_.iterate()).missed))
    {
        fallback_.extend(patience());
    }
}

bool Engine::reached() const
{
    const Check gap = stopping::gap_of(record_, tolerances_);
    const bool wider = gap.verdict == stopping::Verdict::Failed && gap.value > least_;
    return passed() && closed(record_) && !wider;
}

bool Engine::matched()
{
    fill(*closer_);
    const Claim claim = appraised(*closer_);
    if (claim >= fallback_.claim())
    {
        return true;
    }
    if (fallback_.yields(*closer_, claim))
    {
        fallback_.swap(*closer_);
        fallback_.allow(patience());
    }
    return false;
}

bool Engine::crossed()
{
    if (trouble_ || measures_.feasibility.verdict != stopping::Verdict::Passed)
    {
        return false;
    }
    if (refused_)
    {
        return ruling_.excused;
    }
    const bool costly = !absorbs(record_.missed) && policy_.holds(without_misses(record_));
    return costly && (admitted() || ruling_.excused);
}

void Engine::improve()
{
    const stopping::Record excused = without_misses(record_);
    if (!fallback_.excused() || !closed(excused) || 2.0 * gap_of(record_) > least_)
    {
        return;
    }
    fill(*closer_);
    closer_->misses = Misses::Excused;
    policy_.recheck(excused, closer_->report);
    if (!fallback_.yields(*closer_, appraised(*closer_)))
    {
        return;
    }
    least_ = gap_of(record_);
    fallback_.swap(*closer_);
    fallback_.allow(patience());
}

bool Engine::passed() const noexcept
{
    return stopping::converged(*report_) && !refused_ && !trouble_;
}

bool Engine::closed(const stopping::Record &record) const noexcept
{
    return preset_ != Stopping::Auto || exit_ != nullptr ||
           stopping::gap_of(record, tolerances_).verdict != stopping::Verdict::Failed;
}

bool Engine::halted() const noexcept
{
    return stopping::limit_of(*report_) != nullptr || stopping::detection_of(*report_) != nullptr;
}

Index Engine::last() const noexcept
{
    return fallback_.held() ? fallback_.last() : last_;
}

bool Engine::expired() const noexcept
{
    return iteration_ >= last() || halted();
}

Outcome Engine::found() const
{
    return {.iterate = iterate_,
            .report = *report_,
            .iterations = iteration_,
            .misses = misses_,
            .definite = definite_};
}

void Engine::fill(Outcome &outcome) const
{
    outcome.iterate = iterate_;
    outcome.report = *report_;
    outcome.iterations = iteration_;
    outcome.misses = misses_;
    outcome.definite = definite_;
}

void Engine::keep()
{
    Outcome first = found();
    const Claim claim = appraised(first);
    const Index limit = claim == Claim::Global ? iteration_ : patience();
    if (yields(first, claim))
    {
        fallback_.hold(std::move(first), claim, limit);
    }
    else
    {
        fallback_.allow(limit);
    }
    if (!fallback_.spent(iteration_))
    {
        debug(timing_.stream, "the convergence tests pass and the gap is still open");
        sharpen();
    }
}

bool Engine::suspect() const noexcept
{
    const bool lower = saddle_.below(values_.objective, 0.0);
    return lower && !definite_ && !exited_ && !halted() && passed();
}

std::optional<Outcome> Engine::doubted()
{
    if (halted() || (reached() && !suspect() && !fallback_.doubtful()))
    {
        return std::nullopt;
    }
    if (reached())
    {
        Outcome last = found();
        const Claim claim = appraised(last);
        if (yields(last, claim))
        {
            const bool open = claim == Claim::Local && suspect();
            return open ? std::optional(std::move(last)) : std::nullopt;
        }
    }
    if (!fallback_.doubtful())
    {
        return std::nullopt;
    }
    back();
    return suspect() ? std::optional(found()) : std::nullopt;
}

Index Engine::patience() const noexcept
{
    return 2 * iteration_;
}

void Engine::stow(Outcome saddle)
{
    const Real accuracy = stopping::gap_threshold(record_, tolerances_);
    const Real margin = (std::max)(accuracy, record_.gap.value_or(0.0));
    margin_ = margin;
    allowed_ = whole_.missed.total;
    fallback_.leave(std::move(saddle), patience());
    if (saddle_.beaten(margin))
    {
        fallback_.refute(limit_);
    }
    pursuing_ = false;
}

bool Engine::descended()
{
    const auto hessian = roles_.hessian->evaluate(iterate_, values_, timing_);
    if (!hessian || hessian->empty())
    {
        return false;
    }
    progress_.factors = 0;
    if (!refactored(*hessian))
    {
        return false;
    }
    const Loose loose{.rows = values_.rows, .multipliers = recorder_.loose(iterate_.lambda)};
    const std::optional<Accepted> accepted = saddle_.descent(*hessian, loose, progress_.mu);
    if (accepted)
    {
        descend(*accepted);
    }
    return accepted.has_value();
}

bool Engine::refactored(std::span<const Real> hessian)
{
    roles_.correction->remember();
    roles_.kkt->remember();
    const Delta delta = roles_.correction->first(progress_.mu, 0.0);
    const Factoring factoring = factored(hessian, delta);
    roles_.kkt->recall();
    roles_.correction->recall();
    return factoring == Factoring::Done;
}

void Engine::descend(const Accepted &accepted)
{
    const Measures corner = line_.current(progress_.mu);
    renew();
    roles_.globalization->augment(corner);
    std::ranges::fill(direction_.x, 0.0);
    std::ranges::fill(direction_.s, 0.0);
    const Real length = accepted.lengths.primal;
    move(direction_, line_.correction(), {.primal = length, .rows = 0.0, .bounds = 0.0});
    blocks_.select(iterate_.x, iterate_.s, u_);
    const Real dual = respond();
    move(iterate_, direction_, {.primal = 1.0, .rows = 0.0, .bounds = dual});
    moved({.lengths = {.primal = length, .dual = dual}, .trials = accepted.trials}, 0);
    forget();
}

void Engine::forget() noexcept
{
    restored_ = false;
    former_.held = false;
}

void Engine::prolong() noexcept
{
    if (improved())
    {
        fallback_.refute(limit_);
        pursuing_ = false;
    }
    else if (lower(0.0, 0.0))
    {
        fallback_.prolong(patience());
    }
}

bool Engine::improved() noexcept
{
    if (!lower(0.0, margin_))
    {
        return false;
    }
    const Real missed = recorder_.priced(fallback_.iterate()).missed.total;
    return lower(missed - allowed_, margin_);
}

bool Engine::lower(Real missed, Real margin) const noexcept
{
    const bool feasible = measures_.feasibility.verdict == stopping::Verdict::Passed;
    const Real objective = values_.objective + missed + saddle_.charge(progress_.theta);
    return fallback_.saddle() && feasible && saddle_.below(objective, margin);
}

bool Engine::yields(const Outcome &later, Claim claim) const noexcept
{
    const bool level = fallback_.saddle() && !saddle_.below(values_.objective, 0.0);
    const Claim own = later.definite ? claim : Claim::None;
    return level ? own > fallback_.claim() : fallback_.yields(later, claim);
}

Outcome Engine::held()
{
    Outcome outcome = fallback_.take(*report_, iteration_);
    if (outcome.report.saddle && trouble_)
    {
        outcome.report.status = TerminationStatus::NumericalTrouble;
        outcome.stuck = std::move(stuck_);
    }
    return outcome;
}

void Engine::sharpen()
{
    pursuing_ = true;
    measures_ = measured();
}

bool Engine::absorbs(const stopping::Products &missed) const
{
    return missed.total <= stopping::gap_threshold(record_, tolerances_);
}

void Engine::tighten()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "tighten");
    const Parts &net = recorder_.net();
    const Pressure pressure{.x = net.x, .s = net.s, .lambda = iterate_.lambda, .absorbed = quota()};
    if (!form_.tighten(iterate_.x, iterate_.s, pressure))
    {
        return;
    }
    inform(timing_.stream, "the bounds the point crosses move back within the gap tolerance");
    unsettled_ = true;
    blocks_.tighten(form_);
    resettle();
    take_record();
    measures_ = measured();
    progress_.mu = (std::max)(progress_.mu, owed());
}

void Engine::resettle()
{
    blocks_.select(iterate_.x, iterate_.s, u_);
    progress_.mu = blocks_.average(u_, iterate_.w);
    roles_.barrier->reset();
    renew();
    restored_ = false;
    moved({}, 0);
}

Real Engine::quota() const
{
    const Counts counts = form_.counts();
    const Index terms = blocks_.size() + counts.rows - counts.slacks;
    return kAbsorbed * stopping::gap_threshold(record_, tolerances_) /
           static_cast<Real>((std::max)(Index{1}, terms));
}

Claim Engine::appraised(const Outcome &outcome)
{
    return referee_ == nullptr ? outcome.report.claim : referee_->appraise(outcome);
}

void Engine::take_record()
{
    measure(form_, blocks_, values_, iterate_, progress_.mu, residuals_, timing_);
    whole_ = recorder_.record(values_, iterate_, residuals_, timing_);
    whole_.iteration = iteration_;
    whole_.deadline = &deadline_;
    record_ = whole_;
    if (misses_ == Misses::Excused)
    {
        record_.gap = recorder_.held_gap();
        record_.missed = {};
    }
}

void Engine::check()
{
    take_record();
    report_ = &policy_.decide(record_, timing_);
    measures_ = measured();
    progress_.iteration = iteration_;
    progress_.objective = values_.objective;
    progress_.primal = linalg::infinity_norm(residuals_.primal);
    progress_.theta = violation_.norm(residuals_.primal);
    progress_.dual = stopping::check_of(*report_, stopping::kStationarity).value;
    progress_.complementarity = stopping::check_of(*report_, stopping::kComplementarity).value;
}

stopping::Measures Engine::measured() const
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "measures");
    return stopping::measures(record_, tolerances_, pursuing_ ? Stopping::Gap : preset_);
}

bool Engine::advanced()
{
    const auto hessian = roles_.hessian->evaluate(iterate_, values_, timing_);
    if (!hessian)
    {
        fail("the Hessian is not finite");
        return false;
    }
    progress_.factors = 0;
    const Delta delta = roles_.correction->first(progress_.mu, shift());
    const Factoring factoring = factored(*hessian, delta);
    if (ended(factoring))
    {
        return false;
    }
    if (factoring == Factoring::Refused)
    {
        return restored("the KKT matrix has the wrong inertia");
    }
    return searched(*hessian);
}

Real Engine::shift() const noexcept
{
    if (affine_)
    {
        return 0.0;
    }
    return Leeway::shift(linalg::infinity_norm(residuals_.primal),
                         linalg::infinity_norm(iterate_.lambda));
}

bool Engine::ended(Factoring factoring)
{
    switch (factoring)
    {
    case Factoring::Done:
    case Factoring::Refused:
        return false;
    case Factoring::Unsolved:
        fail(std::string(kUnsolved));
        return true;
    case Factoring::Stopped:
        check();
        return true;
    case Factoring::Failed:
        fail("the KKT matrix is not finite");
        return true;
    }
    return true;
}

bool Engine::searched(std::span<const Real> hessian)
{
    target();
    rest_.watch(stopping::errors_of(measures_));
    if (rest_.reached())
    {
        discount();
        if (rounded())
        {
            return false;
        }
        if (!lowered())
        {
            return escaped("the last steps prove no progress");
        }
    }
    if (!directed())
    {
        return false;
    }
    if (take_step())
    {
        return stepped();
    }
    const Factoring factoring = strengthened(hessian);
    if (ended(factoring))
    {
        return false;
    }
    if (factoring == Factoring::Done && take_step())
    {
        return stepped();
    }
    return escaped("the line search found no acceptable step");
}

bool Engine::escaped(std::string_view text)
{
    discount();
    if (pursuing_ || settled() || rounded())
    {
        return false;
    }
    return loosened() || restored(text);
}

bool Engine::stepped()
{
    forget();
    follow(roles_.barrier->accepted(progress_.mu));
    return true;
}

bool Engine::directed()
{
    direction_ = probe_.direction(progress_.mu);
    if (all_finite(direction_))
    {
        return true;
    }
    fail(std::string(kUnsolved));
    return false;
}

Engine::Factoring Engine::strengthened(std::span<const Real> hessian)
{
    if (!feasible())
    {
        return Factoring::Refused;
    }
    const std::optional<Delta> delta = roles_.correction->stronger(progress_.mu);
    if (!delta)
    {
        return Factoring::Refused;
    }
    const Factoring factoring = factored(hessian, *delta);
    if (factoring != Factoring::Done)
    {
        return factoring;
    }
    direction_ = probe_.direction(progress_.mu);
    return all_finite(direction_) ? Factoring::Done : Factoring::Unsolved;
}

Engine::Factoring Engine::factored(std::span<const Real> hessian, Delta delta)
{
    const linalg::Inertia expected = roles_.kkt->expected();
    bool singular = false;
    while (roles_.kkt->assemble(iterate_,
                                values_,
                                hessian,
                                delta,
                                roles_.correction->retained(delta),
                                timing_))
    {
        ++progress_.factors;
        const linalg::Report &report = roles_.kkt->factor(timing_);
        singular = singular || Correction::singular(report);
        const Factoring verdict = judged(report, expected);
        if (verdict == Factoring::Done)
        {
            accept(singular, delta);
            return Factoring::Done;
        }
        if (deadline_.reached())
        {
            return Factoring::Stopped;
        }
        const std::optional<Delta> retried =
            roles_.correction->retry(report, expected, progress_.mu);
        if (!retried)
        {
            return verdict;
        }
        delta = *retried;
    }
    return Factoring::Failed;
}

Engine::Factoring Engine::judged(const linalg::Report &report, const linalg::Inertia &expected)
{
    if (!roles_.correction->accepts(report, expected))
    {
        return Factoring::Refused;
    }
    probe_.clear();
    return probe_.solves(progress_.mu) ? Factoring::Done : Factoring::Unsolved;
}

void Engine::accept(bool singular, Delta delta)
{
    progress_.delta = delta.w;
    progress_.deltac = delta.c;
    definite_ = !(delta.w > 0.0);
    note_shift(singular, delta);
}

void Engine::note_exact()
{
    const Band band = tolerances_.complementarity();
    if (exact_noted_ || blocks_.size() == 0 || !stopping::exact(band))
    {
        return;
    }
    warn(timing_.stream,
         "the complementarity test cannot pass with " + zero_options(band) + " at zero");
    exact_noted_ = true;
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

Subproblem Engine::subproblem() const noexcept
{
    const Check &stationarity = measures_.stationarity;
    return {.u = u_,
            .w = iterate_.w,
            .stationarity = stationarity.value / stationarity.scale,
            .primal = progress_.primal,
            .scale = misses_ == Misses::Counted ? 1.0 : measures_.complementarity.scale,
            .threshold = (std::min)(measures_.barrier, ruling_.threshold),
            .error = stopping::error_of(measures_)};
}

void Engine::target()
{
    blocks_.select(iterate_.x, iterate_.s, u_);
    follow(floored(roles_.barrier->update(progress_.mu, subproblem(), probe_, timing_)));
    progress_.clipped = roles_.barrier->clipped();
    progress_.mode = roles_.barrier->mode();
    progress_.sigma = sigma();
}

Shift Engine::floored(Shift shift) const noexcept
{
    const Real least = unsettled_ ? owed() : 0.0;
    if (!(shift.mu < least))
    {
        return shift;
    }
    const Real mu = (std::min)(progress_.mu, least);
    return {.mu = mu, .changed = mu < progress_.mu};
}

Real Engine::owed() const noexcept
{
    Real largest = 0.0;
    for (std::size_t i = 0; i < residuals_.primal.size(); ++i)
    {
        largest = larger(largest, std::abs(iterate_.lambda[i] * residuals_.primal[i]));
    }
    return largest;
}

Real Engine::sigma() const noexcept
{
    const Real average = blocks_.average(u_, iterate_.w);
    return average > 0.0 ? progress_.mu / average : 0.0;
}

void Engine::follow(Shift shift)
{
    progress_.mu = shift.mu;
    if (shift.changed)
    {
        renew();
    }
}

void Engine::renew()
{
    rest_.clear();
    roles_.globalization->reset();
}

void Engine::reweight()
{
    if (!form_.weighted() || !form_.reweight(standing(), iterate_.x))
    {
        return;
    }
    form_.evaluate(iterate_.x, values_, timing_);
    renew();
}

Standing Engine::standing()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "standing");
    slopes(form_, values_, iterate_, residuals_.dual.x);
    return {.mu = progress_.mu,
            .slopes = residuals_.dual.x,
            .refused = refused_,
            .restored = restored_};
}

bool Engine::take_step()
{
    const Index before = line_.nonfinite();
    const Lengths lengths = roles_.step->lengths(iterate_, direction_, progress_.mu, timing_);
    const std::optional<Accepted> accepted =
        roles_.globalization->accept(line_, lengths, progress_.mu, timing_);
    if (!accepted)
    {
        return false;
    }
    rest_.note(accepted->silent);
    unsettled_ = unsettled_ && accepted->lengths.primal < 1.0;
    const Iterate &along = accepted->along_correction ? line_.correction() : direction_;
    move(iterate_, along, stride_of(accepted->lengths, row_length_));
    moved(*accepted, line_.nonfinite() - before);
    return true;
}

void Engine::moved(const Accepted &accepted, Index nonfinite)
{
    widen();
    roles_.step->reset(iterate_, progress_.mu, timing_);
    form_.evaluate(iterate_.x, values_, timing_);
    progress_.step = accepted.lengths.primal;
    progress_.zstep = accepted.lengths.dual;
    progress_.trials = accepted.trials;
    progress_.nonfinite = nonfinite;
    progress_.accept = accepted.kind;
}

bool Engine::settled()
{
    if (!feasible() || !confirmed())
    {
        return false;
    }
    inform(timing_.stream, "no step improves the point, which passes the convergence tests");
    trouble_ = true;
    return true;
}

void Engine::discount()
{
    measure_rounding(form_, blocks_, values_, iterate_, rounding_);
}

bool Engine::lowered()
{
    Subproblem rest = subproblem();
    rest.stationarity =
        stationarity_of(residuals_.dual, rounding_.dual) / measures_.stationarity.scale;
    rest.primal = linalg::excess_norm(residuals_.primal, rounding_.primal);
    rest.rounding = rounding_.gaps;
    const Shift shift = roles_.barrier->rested(progress_.mu, rest);
    follow(shift);
    progress_.sigma = sigma();
    return shift.changed;
}

bool Engine::rounded()
{
    if (exit_ == nullptr)
    {
        return false;
    }
    report_ = &policy_.decide(recorder_.beyond(record_, residuals_, rounding_), timing_);
    refused_ = refuses();
    trouble_ = refused_;
    return stopping::converged(*report_);
}

bool Engine::loosened()
{
    if (exit_ != nullptr || misses_ == Misses::Counted || !feasible())
    {
        return false;
    }
    const Timer timer(timing_.stream, timing_.tree, "ipm", "loosen");
    if (!form_.loosen(iterate_.x, values_.rows, iterate_.s, tolerances_))
    {
        return false;
    }
    inform(timing_.stream, "the bounds at the point move within the feasibility tolerance");
    hold();
    recentre();
    renew();
    restored_ = false;
    moved({}, 0);
    reprice();
    return true;
}

bool Engine::confirmed()
{
    return referee_ != nullptr && admitted();
}

void Engine::hold()
{
    if (former_.held)
    {
        return;
    }
    std::ranges::copy(iterate_.lambda, former_.lambda.begin());
    std::ranges::copy(iterate_.w, former_.w.begin());
    former_.held = true;
}

void Engine::revert()
{
    if (!former_.held || claim() != Claim::None || confirmed())
    {
        return;
    }
    std::ranges::copy(former_.lambda, iterate_.lambda.begin());
    std::ranges::copy(former_.w, iterate_.w.begin());
}

void Engine::recentre()
{
    blocks_.select(iterate_.x, iterate_.s, u_);
    blocks_.loosen(form_);
    blocks_.select(iterate_.x, iterate_.s, du_);
    for (std::size_t k = 0; k < u_.size(); ++k)
    {
        if (du_[k] > u_[k])
        {
            iterate_.w[k] = progress_.mu / du_[k];
        }
    }
}

void Engine::reprice()
{
    const Real kept = stationarity();
    std::ranges::copy(iterate_.lambda, direction_.lambda.begin());
    std::ranges::fill(iterate_.lambda, 0.0);
    if (!(stationarity() < kept))
    {
        std::ranges::copy(direction_.lambda, iterate_.lambda.begin());
    }
}

Real Engine::stationarity()
{
    measure(form_, blocks_, values_, iterate_, progress_.mu, residuals_, timing_);
    return stationarity_of(residuals_.dual);
}

bool Engine::restored(std::string_view text)
{
    if (pursuing_ || feasible() || recovery() == nullptr)
    {
        stuck(std::string(text));
        return false;
    }
    const Timer timer(timing_.stream, timing_.tree, "ipm", "restore");
    const Measures corner = line_.current(progress_.mu);
    roles_.globalization->augment(corner);
    rest_.clear();
    debug(timing_.stream, "restoration starts");
    const Entry entry{.point = iterate_, .residual = residuals_.primal, .mu = progress_.mu};
    const Target target{
        .line = line_,
        .goal = {.globalization = *roles_.globalization, .theta = corner.theta, .mu = progress_.mu},
        .recorder = recorder_,
        .referee = referee_};
    const Span span{.first = iteration_, .last = last()};
    const Resumed resumed = recovery_->run(entry, span, target);
    debug(timing_.stream, "restoration ends");
    iteration_ = resumed.last;
    if (resumed.exited)
    {
        leave();
        follow(roles_.barrier->restored(progress_.mu));
        restored_ = true;
        return true;
    }
    stopped(resumed.claim);
    return false;
}

void Engine::stopped(Claim claim)
{
    const bool converged = claim != Claim::None;
    if (converged || nearer())
    {
        leave();
    }
    check();
    if (concluded())
    {
        return;
    }
    if (converged && measures_.feasibility.verdict == stopping::Verdict::Failed)
    {
        missed();
        infeasible_ = violated();
    }
    if (infeasible_)
    {
        return;
    }
    stuck("the restoration phase stopped without an acceptable point");
}

bool Engine::nearer()
{
    const auto &[point, values] = recovery_->land();
    return share_at(values, point) < share_at(values_, iterate_);
}

Real Engine::share_at(const Values &values, const Iterate &point)
{
    const std::optional<Real> whole = referee_ == nullptr ? std::nullopt : referee_->share(point);
    return whole ? *whole : recorder_.share(values, point.x);
}

bool Engine::violated()
{
    discount();
    const stopping::Record record = recorder_.beyond(record_, residuals_, rounding_);
    return stopping::feasibility_of(record, tolerances_).verdict == stopping::Verdict::Failed;
}

bool Engine::feasible()
{
    if (measures_.feasibility.verdict == stopping::Verdict::Passed)
    {
        return true;
    }
    discount();
    return recorder_.within(rounding_.primal);
}

bool Engine::reopens() const noexcept
{
    return !refused_ && form_.slices().empty();
}

void Engine::stuck(const std::string &text)
{
    if (!reopens())
    {
        share_ = kInfinity;
        fail(text);
        return;
    }
    trouble_ = true;
    stuck_ = text;
    share_ = (std::min)(share_, recorder_.share(values_, iterate_.x));
}

void Engine::missed()
{
    recovery_->multipliers(iterate_);
    if (form_.slices().empty())
    {
        share_ = recorder_.evidence(values_, iterate_, timing_).share();
    }
}

Recovery *Engine::recovery()
{
    if (recovery_ != nullptr)
    {
        return recovery_.get();
    }
    Problem *inner = elastic();
    if (inner == nullptr)
    {
        return nullptr;
    }
    const Timer timer(timing_.stream, timing_.tree, "ipm", "recovery");
    recovery_ = std::make_unique<Recovery>(
        Inner{.problem = *inner, .brick = *roles_.restore, .outer = form_},
        registry_,
        lookup_,
        preset_,
        deadline_,
        timing_);
    return recovery_.get();
}

void Engine::leave()
{
    blocks_.select(iterate_.x, iterate_.s, u_);
    recovery_->recover(direction_.x, direction_.s);
    std::ranges::transform(direction_.x, iterate_.x, direction_.x.begin(), std::minus<>());
    std::ranges::transform(direction_.s, iterate_.s, direction_.s.begin(), std::minus<>());
    const Real dual = respond();
    move(iterate_, direction_, {.primal = 0.0, .rows = 0.0, .bounds = dual});
    recovery_->recover(iterate_.x, iterate_.s);
    moved({.lengths = {.primal = 1.0, .dual = dual}, .trials = 0}, 0);
}

Real Engine::respond()
{
    blocks_.apply(direction_.x, direction_.s, du_);
    response_.dual(u_, iterate_.w, du_, progress_.mu, direction_.w);
    return roles_.step->lengths(iterate_, direction_, progress_.mu, timing_).dual;
}

void Engine::widen()
{
    const Timer timer(timing_.stream, timing_.tree, "ipm", "widen");
    blocks_.select(iterate_.x, iterate_.s, u_);
    progress_.moved = blocks_.widen(iterate_.x, u_, Tolerances::gap_floor(progress_.mu));
}

void Engine::fail(const std::string &text)
{
    trouble_ = true;
    if (fallback_.held() && !fallback_.saddle())
    {
        debug(timing_.stream, "the gap stays open: " + text);
        return;
    }
    warn(timing_.stream, text);
}

void Engine::restart(bool corrections)
{
    const std::span<const Real> weights = violation_.weights();
    rest_.clear();
    definite_ = false;
    roles_.globalization->prepare({.iterations = limit_,
                                   .unit = Tolerances::violation_unit(weights),
                                   .scale = Tolerances::violation_scale(weights),
                                   .corrections = corrections});
}

TerminationStatus Engine::status() const noexcept
{
    if (trouble_)
    {
        return TerminationStatus::NumericalTrouble;
    }
    if (refused_)
    {
        return stopping::limit_of(*report_)->status;
    }
    return infeasible_ ? TerminationStatus::LocallyInfeasible : report_->status;
}

Claim Engine::claim() const noexcept
{
    if (trouble_ || refused_)
    {
        return Claim::None;
    }
    return infeasible_ ? Claim::Local : report_->claim;
}

Outcome Engine::outcome()
{
    const bool lower = improved();
    if (fallback_.held() && !lower && !reached())
    {
        return held();
    }
    revert();
    Outcome last{.iterate = std::move(iterate_),
                 .report = *report_,
                 .iterations = iteration_,
                 .misses = misses_,
                 .definite = definite_,
                 .share = share_,
                 .stuck = std::move(stuck_)};
    last.report.status = status();
    last.report.claim = claim();
    if (fallback_.held() && !lower && !yields(last, appraised(last)))
    {
        return fallback_.take(last.report, iteration_);
    }
    return last;
}

}
