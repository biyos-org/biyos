#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/deadline.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/product/absorb.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "linalg/symbolic/merge.hpp"
#include "linalg/symbolic/sources.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Scratch
{
    std::vector<Index> map;
    std::vector<Index> places;
    std::vector<signed char> signs;
    std::vector<Real> references;
    std::vector<Factored> batch;

    void reserve(Index front, Index size);
};

struct Quota
{
    Offset growth = kLargestOffset;
    Offset sides = 0;
};

struct Plan
{
    const symbolic::Tree &tree;
    const symbolic::Children &children;
    const Entries &entries;
    const Split &split;
    const Deadline *deadline;
    Quota quota;
};

struct Input
{
    std::span<const Real> values;
    std::span<const Real> scale;
    Signs signs;
    std::span<const Real> references;
    Pivoting::Settings settings;
};

struct Tools
{
    Kernel &kernel;
    Pivoting &pivoting;
    Store &store;
    Stack &stack;
    std::span<Stack> held;
    Scratch &scratch;
};

enum class State
{
    Fitted,
    Short,
    Halted,
    Spent,
};

struct Outcome
{
    State state;
    Room need;
    Offset peak;
    symbolic::Load growth;
    Tally tally;
};

class Pass
{
  public:
    Pass(const Plan &plan, const Input &input, const Tools &tools, Index shelf);

    Outcome run(const Room &room);

  private:
    struct Frame
    {
        Shape opened;
        Index summed;
        Index delays;

        Index place(Index row) const noexcept;
    };

    struct Cursor
    {
        Offset at;
        Offset away;
        Index owner;
    };

    bool halted() const;
    void charge(Index node, const Frame &frame) noexcept;
    bool spent() const noexcept;
    Outcome outcome(State state, const Room &need, const Tally &tally) const noexcept;
    Index join(Index task, Index node);
    bool owns(Index node) const noexcept;
    const symbolic::Node &node_at(Index node) const noexcept;
    Frame frame_of(Index node) const noexcept;
    Room need_of(const Frame &frame) const noexcept;
    Room held_need() const noexcept;
    bool hold();
    Shape shape_of(Index node) const noexcept;
    Offset incoming(Index node) const noexcept;
    void gather(Index node, std::span<Index> variables) const;
    void assemble(Index node,
                  const Frame &frame,
                  std::span<const Index> variables,
                  Tile<Real> front) const;
    std::span<const Index> map_of(Index child, const Frame &frame, Index offset) const;
    Tile<const Real> block_of(Index child, Cursor &cursor) const;
    void extend(Index node, const Frame &frame, Offset base, Tile<Real> front);
    std::span<const Index> places_of(Index node, const Frame &frame) const;
    Factored factored_of(const symbolic::Source &source) const;
    void absorb(Index node, const Frame &frame, Tile<Real> front);
    Signs signs_of(std::span<const Index> variables, Index summed);
    std::span<const Real> references_of(std::span<const Index> variables, Index summed);
    bool eliminate(Index node, const Frame &frame, Tally &tally);

    Plan plan_;
    Input input_;
    Tools tools_;
    Index shelf_;
    Stack &stack_;
    symbolic::Load growth_;
};

}
