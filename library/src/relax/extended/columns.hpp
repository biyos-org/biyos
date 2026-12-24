#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"

#include <span>
#include <unordered_map>
#include <variant>
#include <vector>

namespace biyos::relax
{

inline constexpr Index kUnit = -1;

struct Pair
{
    Index row;
    Index column;
};

struct Form
{
    Real constant = 0.0;
    std::vector<LinearTerm> terms;
};

using Definition = std::variant<Pair, Form>;

class Columns
{
  public:
    explicit Columns(Index users) noexcept;

    Index users() const noexcept;
    Index size() const noexcept;
    std::span<const Definition> definitions() const noexcept;
    const Definition &definition(Index column) const noexcept;

    Index product(Index left, Index right);
    LinearTerm scaled(LinearTerm term, Real factor);
    LinearTerm named(Form form);
    Form gathered(std::vector<LinearTerm> terms);

  private:
    Index define(Definition definition);
    Index alias(LinearTerm term);

    Index users_;
    std::vector<Definition> definitions_;
    std::unordered_map<Bits, Index> products_;
};

}
