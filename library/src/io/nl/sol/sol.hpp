#pragma once

#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "model/model.hpp"

#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace biyos::nl
{

struct Solution
{
    TerminationStatus termination;
    Claim claim;
    Real objective;
    std::span<const Real> x;
    std::span<const Real> rows;
};

Real dual_sign(const Model &model) noexcept;

class Sol
{
  public:
    Sol(const Model &model, const Solution &solution);

    void print(std::ostream &output) const;

  private:
    std::string message_;
    std::vector<Real> duals_;
    std::vector<Real> primals_;
    std::vector<Offset> options_;
    std::optional<Real> vbtol_;
    int code_;
};

}
