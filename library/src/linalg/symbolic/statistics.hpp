#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"

#include <span>

namespace biyos::linalg::symbolic
{

struct Statistics
{
    Offset entries;
    Offset stored;
    Offset flops;
    Index supernodes;
    Index front;
    Index depth;
    Offset stack;
};

struct Slack
{
    Offset stored;
    Offset stack;
    Index front;
};

Statistics statistics_of(std::span<const Node> nodes, std::span<const Index> counts, Offset stack);
Slack slack_of(const Statistics &statistics, Real ratio);

}
