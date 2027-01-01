#pragma once

#include "core/numbers.hpp"
#include "expr/graph/graph.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <unordered_map>
#include <vector>

namespace biyos
{

constexpr std::size_t kDegree = 2;

struct Monomial
{
    Real coefficient;
    bool fits;
    std::array<Index, kDegree> variables;
    std::size_t degree;
    std::vector<Offset> compounds;
};

Monomial monomial_of(const Graph &graph, Offset product, Real factor);

class Monomials
{
  public:
    explicit Monomials(const Graph &graph);

    std::optional<Monomial> expand(Offset product);
    std::optional<Monomial> square(Offset base);

  private:
    std::optional<Monomial> finish(Monomial monomial);
    bool expands(const Monomial &monomial) const noexcept;
    bool push_unknown(const Monomial &monomial);
    void settle();
    bool resolve(Offset factor);
    std::optional<Monomial> combined(Monomial monomial) const;

    const Graph &graph_;
    std::unordered_map<Offset, std::optional<Monomial>> known_;
    std::vector<Offset> stack_;
};

}
