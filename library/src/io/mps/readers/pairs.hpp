#pragma once

#include "core/numbers.hpp"
#include "io/draft/draft.hpp"
#include "io/utils/lines.hpp"

#include <cstddef>
#include <vector>

namespace biyos
{

struct PairLine
{
    DraftEntry pair;
    std::size_t number;
};

class Pairs
{
  public:
    void read(const Lines &lines, const Draft &draft);
    void close_triangle(const Lines &lines, Draft &draft);
    void close_matrix(const Lines &lines, Draft &draft);

  private:
    void sort(const Lines &lines, const Draft &draft);
    void check_mirror(const Lines &lines, const Draft &draft, const PairLine &read) const;

    std::vector<PairLine> read_;
};

}
