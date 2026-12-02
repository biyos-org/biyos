#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/tally.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Scratch
{
    std::vector<Index> map;
    std::vector<signed char> signs;

    void reserve(Index front);
};

struct Plan
{
    const symbolic::Tree &tree;
    const symbolic::Children &children;
    const Entries &entries;
};

struct Input
{
    std::span<const Real> values;
    std::span<const Real> scale;
    Signs signs;
    Pivoting::Settings settings;
};

struct Tools
{
    Kernel &kernel;
    Pivoting &pivoting;
    Store &store;
    Stack &stack;
    Scratch &scratch;
};

struct Outcome
{
    bool fits;
    Room need;
    Index node;
    Tally tally;
};

class Pass
{
  public:
    Pass(const Plan &plan, const Input &input, const Tools &tools);

    Outcome run(const Room &room);

  private:
    struct Frame
    {
        Index front;
        Index summed;
        Index delays;
    };

    const symbolic::Node &node_at(Index node) const noexcept;
    Frame frame_of(Index node) const noexcept;
    Room need_of(const Frame &frame) const noexcept;
    Offset incoming(Index node) const noexcept;
    void gather(Index node, std::span<Index> variables) const;
    void assemble(Index node,
                  const Frame &frame,
                  std::span<const Index> variables,
                  Tile<Real> front) const;
    void extend(Index node, const Frame &frame, Offset base, Tile<Real> front);
    Signs signs_of(std::span<const Index> variables, Index summed);
    bool eliminate(Index node, const Frame &frame, Tally &tally);

    Plan plan_;
    Input input_;
    Tools tools_;
};

}
