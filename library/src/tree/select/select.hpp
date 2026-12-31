#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "tree/domain.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace biyos::tree
{

struct Entry
{
    std::uint64_t id;
    Index parent;
    Index depth;
    Real bound;
    Real estimate;
    Index slot;
};

class NodeSelector : public Brick
{
  public:
    static constexpr std::string_view kRole = "select";
    static constexpr Option kOption = Option::NodeSelect;

    virtual void start(Depths depths) = 0;
    virtual void open(const Entry &entry) = 0;
    virtual void close(const Entry &entry) = 0;
    virtual std::optional<Index> next(Real incumbent) const = 0;
};

}
