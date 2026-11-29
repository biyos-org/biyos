#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"

#include <string>
#include <vector>

namespace biyos::linalg
{

struct Ldl
{
    Block factors;
    std::vector<Real> subdiagonal;
    std::vector<Index> pivots;
    Real norm;
};

struct Workspace
{
    std::vector<Real> reals;
    std::vector<Index> indices;
};

Ldl ldl_for(Index n);
Workspace workspace_for(Index n);
void factor(const Block &a, Ldl &ldl, Workspace &work, const Timing &timing);
std::string side_mismatch(Index rows, Index columns);
void check_side(const Ldl &ldl, Index rows);
void solve(const Ldl &ldl, Block &b, const Timing &timing);
void solve(const Ldl &ldl, Tile<Real> b, const Timing &timing);
Real reciprocal_condition(const Ldl &ldl, Workspace &work, const Timing &timing);

}
