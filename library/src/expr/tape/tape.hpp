#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"
#include "expr/graph/node.hpp"
#include "expr/sparsity/reach.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace biyos
{

constexpr std::size_t kCacheBytes = 32 * 1024;
constexpr Offset kBudget = to_offset(kCacheBytes / sizeof(Real));

struct Instruction
{
    Operator op;
    std::uint32_t target;
    std::uint32_t first;
    std::uint32_t second;
    std::uint64_t payload;
};

static_assert(sizeof(Instruction) == 24);

struct Run
{
    std::uint32_t begin;
    std::uint32_t end;
};

struct Block
{
    Offset begin;
    std::uint32_t width;
    std::vector<Instruction> instructions;
    std::vector<std::uint32_t> operands;
    std::vector<Real> weights;
    std::vector<Offset> loads;
    std::vector<std::uint32_t> outputs;
    std::vector<Run> runs;
    std::vector<Offset> starts;
    std::vector<Run> reads;
    std::vector<Offset> read_starts;
    std::vector<std::uint32_t> places;
    Offset origin;
};

class Tape
{
  public:
    Tape(const Graph &graph, std::span<const Offset> roots, Offset budget = kBudget);

    Offset roots() const noexcept;
    Offset variables() const noexcept;
    Offset pinned() const noexcept;
    std::uint32_t width() const noexcept;
    Offset prepass() const noexcept;
    std::span<const Block> blocks() const noexcept;
    std::span<const Run> runs(Offset root) const;
    const Pattern &pattern() const noexcept;
    std::span<const Range> route(Offset root) const noexcept;
    Offset length(Offset root) const;
    Offset partials() const noexcept;

  private:
    const Block &partition(Offset root) const;

    std::vector<Block> blocks_;
    Reach reach_;
    Offset roots_ = 0;
    Offset variables_ = 0;
    Offset pinned_ = 0;
    std::uint32_t width_ = 0;
    Offset prepass_ = 0;
    Offset partials_ = 0;
};

const Block &block_of(std::span<const Block> blocks, Offset position) noexcept;

}
