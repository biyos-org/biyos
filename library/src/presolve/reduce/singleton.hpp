#pragma once

#include "core/numeric/tolerances.hpp"
#include "presolve/reduce/reduce.hpp"

namespace biyos::presolve
{

class Singleton final : public Presolver
{
  public:
    explicit Singleton(const Tolerances &tolerances);

  private:
    void do_reduce(const Queue &queue, Reduction &reduction, Queue &changes) override;
    void do_undo(const Matrix &matrix,
                 const Step &step,
                 const Box &box,
                 const Multipliers &multipliers) const noexcept override;
    void do_undo_basis(const Matrix &matrix,
                       const Step &step,
                       const Box &box,
                       const Vertex &vertex) const noexcept override;
    void do_forward(const Matrix &matrix,
                    const Step &step,
                    const Multipliers &multipliers) const noexcept override;
    void do_forward_basis(const Matrix &matrix,
                          const Step &step,
                          const Statuses &statuses) const noexcept override;

    Tolerances tolerances_;
};

}
