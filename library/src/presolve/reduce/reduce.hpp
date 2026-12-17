#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"

#include <string_view>
#include <vector>

namespace biyos::presolve
{

class Rows;
struct Reduction;
struct Step;
struct Multipliers;

struct Queue
{
    std::vector<Index> rows;
    std::vector<Index> columns;
};

class Presolver : public Brick
{
  public:
    static constexpr std::string_view kRole = "reduce";

    void reduce(const Queue &queue, Reduction &reduction, Queue &changes);
    void undo(const Rows &rows, const Step &step, const Multipliers &multipliers) const noexcept;
    void forward(const Rows &rows, const Step &step, const Multipliers &multipliers) const noexcept;

  private:
    virtual void do_reduce(const Queue &queue, Reduction &reduction, Queue &changes) = 0;
    virtual void do_undo(const Rows &rows,
                         const Step &step,
                         const Multipliers &multipliers) const noexcept = 0;
    virtual void do_forward(const Rows &rows,
                            const Step &step,
                            const Multipliers &multipliers) const noexcept = 0;
};

}
