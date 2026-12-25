#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"

#include <string_view>
#include <vector>

namespace biyos::presolve
{

class Matrix;
struct Reduction;
struct Step;
struct Box;
struct Multipliers;
struct Statuses;
struct Vertex;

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
    void undo(const Matrix &matrix,
              const Step &step,
              const Box &box,
              const Multipliers &multipliers) const noexcept;
    void undo(const Matrix &matrix,
              const Step &step,
              const Box &box,
              const Vertex &vertex) const noexcept;
    void forward(const Matrix &matrix,
                 const Step &step,
                 const Multipliers &multipliers) const noexcept;
    void forward(const Matrix &matrix, const Step &step, const Statuses &statuses) const noexcept;

  private:
    virtual void do_reduce(const Queue &queue, Reduction &reduction, Queue &changes) = 0;
    virtual void do_undo(const Matrix &matrix,
                         const Step &step,
                         const Box &box,
                         const Multipliers &multipliers) const noexcept = 0;
    virtual void do_undo_basis(const Matrix &matrix,
                               const Step &step,
                               const Box &box,
                               const Vertex &vertex) const noexcept = 0;
    virtual void do_forward(const Matrix &matrix,
                            const Step &step,
                            const Multipliers &multipliers) const noexcept = 0;
    virtual void do_forward_basis(const Matrix &matrix,
                                  const Step &step,
                                  const Statuses &statuses) const noexcept = 0;
};

}
