#pragma once

#include "core/numbers.hpp"
#include "linalg/front/window.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

struct Refusal
{
    Index column;
    Index witness;
    Real diagonal;
    Real entry;
    Index turn;
    bool stands;
};

class Refusals
{
  public:
    void prepare(Index largest);
    void clear();
    void add(const Refusal &refusal);
    std::span<Refusal> follow(const Window &window);
    Refusal *lapsed();
    Refusal *oldest(Index first);

  private:
    std::vector<Refusal> refusals_;
};

}
