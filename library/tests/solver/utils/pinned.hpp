#pragma once

#include "core/numbers.hpp"
#include "equilibrium.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::test
{

inline const std::vector<Real> kSlopes{
    -2.8839720998933087,
    2.2325640194391134,
    -0.1347113688950774,
    -1.5625386847812655,
};

inline const std::vector<Real> kPlane{
    0.47404659636147684,
    0.27521442723337564,
    -0.80079661519917678,
    -0.88463474622948013,
};
constexpr Real kLevel = 0.1988321691281012;
constexpr Real kHuge = 1e17;

std::vector<Variable> pinned_at(const std::vector<Real> &point);
Polynomial separable(const std::vector<Real> &linear, const std::vector<Real> &squares);
Polynomial weighted(const std::vector<Real> &linear);
Row weighing(const std::vector<Real> &linear, Real lower, Real upper);
Equilibrium origin();
Equilibrium leaf(const std::vector<Real> &point);
Equilibrium sum(const std::vector<Row> &rows);
Row above(Real side);
Row below(Real side);
Row saddle(Real lower, Real upper);
Model shaped(int operation, Real at, Real upper, const std::vector<Real> &values = {});
Model chained(const std::vector<int> &operations, Real factor, Real at, Real upper);
Model sloped(int operation, Real at);
Model buried(Real at, Real light);
Model called(int *status, Real at);
Model covered(Real upper);
Equilibrium matched(Real level, const std::vector<Row> &rows);

}
