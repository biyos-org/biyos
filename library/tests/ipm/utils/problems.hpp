#pragma once

#include "core/numbers.hpp"
#include "quadratic.hpp"
#include "shaped.hpp"

#include <vector>

namespace biyos::test
{

constexpr Real kConcave = -2.0;
constexpr Real kTop = 2.0;

Quadratic equality();
Quadratic opposed();
Quadratic repeated();
Quadratic duplicated();
Quadratic unused();
Quadratic sloped(Real slope);
Quadratic loose();
Quadratic boxed();
Quadratic thin();
Quadratic inequality();
Quadratic linear(const std::vector<Real> &quadratic = {});
Quadratic concave();
Quadratic rowless();
Quadratic ray(Real cost, Real lower = 0.0);
Quadratic pinned(Real value);
Quadratic circle();
Quadratic unit_circle();
Quadratic between(Real lower, Real upper);
Quadratic below(Real upper);
Quadratic distant();
Quadratic outside();
Quadratic dependent();
Quadratic inconsistent();
Quadratic weak();
Quadratic skewed();
Quadratic merged();
Quadratic clash();
Quadratic saddle();
Quadratic tables();
void cone(Shaped &shaped);

}
