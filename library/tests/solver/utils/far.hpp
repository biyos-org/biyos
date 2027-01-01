#pragma once

#include "core/numbers.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"

#include <array>
#include <vector>

namespace biyos::test
{

struct Steep
{
    Real slope = 1e3;
    Index fixed = 10;
};

class Scene
{
  public:
    Scene() = default;
    explicit Scene(const Steep &steep);

    Index add(const Variable &variable, Real start);
    Index free(Real start);
    void earn(Index variable, Real weight);
    void limit(const Row &row);
    void relate(const Relation &relation);
    void apart(Real size);
    void balance(Real size);

    Model model() const;
    const std::vector<Real> &start() const noexcept;

  private:
    Equilibrium problem_;
    std::vector<Real> start_;
};

void add_wells(Model &model, Index function, Index variable);
void add_logarithm(Model &model, Index function, Index variable);
void add_root(Model &model, Index function, Index variable);
void add_power(Model &model, Index variable, Real exponent);
void add_outputs(Model &model, Index variable, const std::array<Real, 3> &outputs);

}
