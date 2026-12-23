#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/columns.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <utility>
#include <vector>

namespace
{

using biyos::Error;
using biyos::ErrorKind;
using biyos::Real;

using Reals = std::vector<Real>;

struct Parts
{
    biyos::simplex::Matrix columns;
    biyos::simplex::Objective objective;
    biyos::simplex::Bounds bounds;
    Reals constants;
};

Parts parts()
{
    return {.columns = {.pattern = biyos::linalg::Columns(1, {0, 1}, {0}), .values = {1.0}},
            .objective = {.costs = {1.0}, .constant = 0.0},
            .bounds = {.lower = {0.0, 0.0},
                       .upper = {1.0, 1.0},
                       .allowances = {.lower = {1e-6, 1e-6}, .upper = {1e-6, 1e-6}}},
            .constants = {2.0}};
}

std::optional<ErrorKind> failure(Parts parts)
{
    try
    {
        biyos::simplex::form_of(std::move(parts.columns),
                                std::move(parts.objective),
                                std::move(parts.bounds),
                                std::move(parts.constants));
    }
    catch (const Error &error)
    {
        return error.kind();
    }
    return std::nullopt;
}

TEST(FormTest, Sizes)
{
    EXPECT_EQ(failure(parts()), std::nullopt);
    Parts values = parts();
    values.columns.values.push_back(1.0);
    EXPECT_EQ(failure(values), ErrorKind::Internal);
    Parts costs = parts();
    costs.objective.costs.clear();
    EXPECT_EQ(failure(costs), ErrorKind::Internal);
    Parts lower = parts();
    lower.bounds.lower.pop_back();
    EXPECT_EQ(failure(lower), ErrorKind::Internal);
    Parts upper = parts();
    upper.bounds.upper.pop_back();
    EXPECT_EQ(failure(upper), ErrorKind::Internal);
    Parts below = parts();
    below.bounds.allowances.lower.pop_back();
    EXPECT_EQ(failure(below), ErrorKind::Internal);
    Parts above = parts();
    above.bounds.allowances.upper.pop_back();
    EXPECT_EQ(failure(above), ErrorKind::Internal);
    Parts constants = parts();
    constants.constants.push_back(1.0);
    EXPECT_EQ(failure(constants), ErrorKind::Internal);
}

}
