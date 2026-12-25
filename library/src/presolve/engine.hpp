#pragma once

#include "core/bricks/registry.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/text/name.hpp"
#include "core/timing/timer.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/notices.hpp"
#include "presolve/reduce/reduce.hpp"
#include "presolve/reduction.hpp"
#include "presolve/statuses.hpp"

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace biyos::presolve
{

enum class Pass
{
    Closure,
    Final,
};

struct Stage
{
    StaticName brick;
    Option option;
    Pass pass;
};

class Engine
{
  public:
    Engine(const Registry &registry, const Lookup &lookup);
    Engine(const Registry &registry, const Lookup &lookup, std::span<const Stage> stages);

    Reduction reduce(const Model &model, Timing timing);
    void undo(const Reduction &reduction, Box box, Multipliers multipliers) const noexcept;
    void undo(const Reduction &reduction, Box box, Vertex vertex) const noexcept;
    void forward(const Reduction &reduction, Multipliers multipliers) const noexcept;
    void forward(const Reduction &reduction, Statuses statuses) const noexcept;

  private:
    struct Member
    {
        StaticName name;
        Pass pass;
        std::unique_ptr<Presolver> brick;
    };

    std::vector<std::size_t> slots_of(Pass pass) const;
    std::vector<Tally> blank_tallies() const;
    void settle(Reduction &reduction, std::span<Tally> tallies, Timing timing);
    void sweep(Reduction &reduction, std::span<Tally> tallies, Timing timing);
    void run(std::size_t slot,
             const Queue &batch,
             Reduction &reduction,
             Queue &changes,
             std::span<Tally> tallies,
             Timing timing);

    std::vector<Member> list_;
    Tolerances tolerances_;
};

}
