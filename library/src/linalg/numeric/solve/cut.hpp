#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Least
{
    Offset part = Offset{1} << 11;
    Offset tree = Offset{1} << 18;
};

class Cut
{
  public:
    Cut(std::span<const symbolic::Node> nodes,
        const symbolic::Children &children,
        const Least &least = {});

    Index parts() const noexcept;
    Index above(Index part) const noexcept;
    std::span<const Index> nodes(Index part) const noexcept;
    std::span<const Index> below(Index node) const noexcept;

  private:
    struct Parts
    {
        std::vector<Index> owners;
        std::vector<Index> above;
        Index size = 0;
    };

    explicit Cut(Parts parts);

    static Parts parts_of(std::span<const symbolic::Node> nodes, std::span<const Index> leaders);

    Parts parts_;
    symbolic::Children nodes_;
    symbolic::Children below_;
};

}
