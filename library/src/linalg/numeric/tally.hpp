#pragma once

#include "core/numbers.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/pivot/pivot.hpp"

namespace biyos::linalg::numeric
{

struct Tally
{
    Counts counts{};
    Index delayed = 0;
    Report::Claim claim = Report::Claim::Exact;

    void add(const Elimination &elimination, Index delayed_out) noexcept;
    void refuse() noexcept;
    void merge(const Tally &other) noexcept;
};

void fill(Report &report, const Tally &tally, const Store &store);

}
