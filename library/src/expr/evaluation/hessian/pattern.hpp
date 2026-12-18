#pragma once

#include "core/numbers.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/tape/tape.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace biyos
{

constexpr Offset kUnlimited = (std::numeric_limits<Offset>::max)();

enum class Bending
{
    None,
    Full,
    Quotient,
    Cross,
};

struct Node
{
    Bending bending;
    std::uint32_t begin;
    std::uint32_t end;
};

struct Shape
{
    std::vector<Entry> entries;
    Offset pushes;
    bool cut;
    std::vector<Node> nodes;
    std::vector<std::uint32_t> operands;
    std::vector<Offset> links;
    std::uint32_t root;
};

class Pusher
{
  public:
    explicit Pusher(const Tape &tape);

    Shape shape(Offset element, Offset limit = kUnlimited);

  private:
    enum class Form
    {
        Constant,
        Variable,
        Unary,
        Binary,
        Listed,
        Branches,
    };

    struct Rule
    {
        Form form;
        Bending bending;
    };

    static Rule rule_of(const Instruction &instruction) noexcept;
    void start(Offset element);
    void walk(const Block &block, std::size_t output);
    void rise(Offset element);
    void enter(const Instruction &instruction, std::span<const std::uint32_t> operands);
    void gather(const Instruction &instruction, Form form, std::span<const std::uint32_t> operands);
    bool over() const noexcept;
    void eliminate();
    void push(std::uint32_t id, std::span<const std::uint32_t> operands);
    void create(const Node &node, std::span<const std::uint32_t> operands);
    void pairs(std::span<const std::uint32_t> operands);
    void link(std::uint32_t a, std::uint32_t b);
    std::vector<Entry> entries();

    const Tape &tape_;
    std::vector<std::uint32_t> local_;
    std::vector<std::uint32_t> occupants_;
    std::vector<std::uint32_t> held_;
    std::vector<Node> nodes_;
    std::vector<std::uint32_t> operands_;
    std::vector<std::vector<std::uint32_t>> rows_;
    std::vector<Offset> links_;
    std::uint32_t variables_ = 0;
    Offset pushes_ = 0;
    Offset limit_ = kUnlimited;
};

}
