#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"
#include "random.hpp"

#include <vector>

namespace biyos::test
{

constexpr Real kReach = 2.0;

struct Drawn
{
    Model model;
    std::vector<Real> x;
    std::vector<Real> rows;
    Real optimum;
};

Drawn draw_convex(Engine &engine, ObjectiveSense sense);

}
