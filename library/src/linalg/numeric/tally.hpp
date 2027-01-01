#pragma once

#include "core/numbers.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/pivot/pivot.hpp"

#include <vector>

namespace biyos::linalg::numeric
{

struct Tally
{
    Counts counts{};
    Index delayed = 0;
    Report::Claim claim = Report::Claim::Exact;

    void add(const Elimination &elimination, Index planned) noexcept;
    void refuse() noexcept;
    void merge(const Tally &other) noexcept;
};

void add_zeros(std::vector<Index> &zeros, const Store &store);
void fill(Report &report, const Tally &tally, const Store &store);

}
