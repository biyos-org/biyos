#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/rows.hpp"
#include "simplex/dual/solves.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/dual/values.hpp"
#include "simplex/enclosure.hpp"
#include "simplex/pricing/pricing.hpp"
#include "simplex/ratio/ratio.hpp"
#include "simplex/run.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace biyos::simplex::dual
{

enum class Rule
{
    Growing,
    Least,
};

enum class End
{
    Solved,
    Unsure,
    Blocked,
    Lost,
    Stopped,
    Trouble,
};

struct Roles
{
    std::unique_ptr<Pricing> pricing;
    std::unique_ptr<Ratio> ratio;
};

class Loop
{
  public:
    Loop(Run &run, Roles roles);

    End run(const Stage &stage, Rule rule);
    bool close(const Stage &stage, Seating seating);
    bool recedes();

    const Values &values() const noexcept;
    std::span<const Real> ray() const noexcept;
    TerminationStatus status() const noexcept;

  private:
    using Claim = bool (Loop::*)() const noexcept;

    void iterate();
    std::optional<Index> pick() const;
    void stop(TerminationStatus status) noexcept;
    void leave(Index position);
    Leaving leaving_at(Index position, Real error) const noexcept;
    void weigh(Index position) noexcept;
    Step choose(Real slope);
    void prove(const Leaving &leaving);
    bool blocked() const noexcept;
    bool falling() const noexcept;
    bool shown(Claim claim);
    bool enclosed();
    void pivot(const Leaving &leaving, const Step &step);
    void exchange(const Leaving &leaving, const Step &step);
    void move(const Leaving &leaving, const Step &step);
    void keep(Index position) noexcept;

    bool passed(Next next);
    void renew();
    void refresh();
    bool recomputed(Seating seating);
    void refactor();
    void judge(Noisy objective) noexcept;
    void report(Real objective) noexcept;

    Run &run_;
    Roles roles_;
    Values values_;
    Rows rows_;
    Solves solves_;
    Enclosure enclosure_;
    std::vector<Real> ray_;
    const Stage *stage_ = nullptr;
    std::optional<End> end_;
    TerminationStatus status_ = TerminationStatus::NotSolved;
    Real small_;
    Index window_;
    Index steps_ = 0;
    Noisy highest_;
    Noisy best_;
    bool stale_ = true;
    bool frozen_ = false;
    bool weighed_ = false;
};

}
