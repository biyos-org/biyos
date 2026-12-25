#include "solver/nlp/build/records.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

namespace biyos::solver::nlp
{

void add(Records &records, Real lower, Real upper, Band own)
{
    records.lower.push_back(lower);
    records.upper.push_back(upper);
    records.own.push_back(own);
}

}
