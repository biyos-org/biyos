#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/marks.hpp"
#include "linalg/lu/solve.hpp"
#include "linalg/lu/upper.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::lu
{

enum class Update
{
    Done,
    Unstable,
    Stale,
};

struct Column
{
    std::span<const Index> rows;
    std::span<const Real> values;
};

struct Change
{
    Index position;
    Column column;
    Real pivot;
};

struct Updates
{
    Etas etas;
    Upper upper;
    std::vector<Real> gains;
    std::vector<Real> norms;
    Offset room = 0;
};

struct Spare
{
    std::vector<Real> work;
    std::vector<Index> steps;
    std::vector<Real> multipliers;
    Marks marks;
};

struct Counts
{
    Offset lower;
    Offset etas;
    Offset upper;
    Offset touched = 0;
    Offset built = 0;

    Offset pass() const noexcept { return lower + etas + upper; }
};

struct Candidate
{
    Index step;
    Real diagonal;
    Real norm;
    Real growth;
    Offset entries;
};

Offset store_of(const Factors &factors, Real store);
void load(Updates &updates, Spare &spare, const Factors &factors, Index size, Offset store);
void check_change(const Change &change, Index size, Spare &spare);
Candidate candidate_of(Product product,
                       const Updates &updates,
                       Scratch &scratch,
                       Spare &spare,
                       const Change &change);
Update judge(const Tolerances &tolerances,
             const Updates &updates,
             const Candidate &candidate,
             const Change &change) noexcept;
void apply(Updates &updates,
           const Candidate &candidate,
           Index position,
           std::span<const Real> spike,
           const Spare &spare);
Counts counts_of(Product product) noexcept;

}
