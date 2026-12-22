#include "cones/kinds.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::ConeKind;
using biyos::dimension_fault;

struct Shape
{
    ConeKind kind;
    std::size_t dimension;
    std::size_t parameters;
    std::string fault;
};

const std::vector<Shape> kShapes{
    {ConeKind::Nonnegative, 1, 0, ""},
    {ConeKind::Nonnegative, 4, 0, ""},
    {ConeKind::SecondOrder, 1, 0, ""},
    {ConeKind::SecondOrder, 3, 0, ""},
    {ConeKind::Rotated, 2, 0, ""},
    {ConeKind::Rotated, 5, 0, ""},
    {ConeKind::Rotated, 1, 0, "dimension 1 is below 2"},
    {ConeKind::Exponential, 3, 0, ""},
    {ConeKind::Exponential, 2, 0, "dimension 2 is not 3"},
    {ConeKind::Exponential, 4, 0, "dimension 4 is not 3"},
    {ConeKind::DualExponential, 3, 0, ""},
    {ConeKind::DualExponential, 1, 0, "dimension 1 is not 3"},
    {ConeKind::Power, 2, 2, ""},
    {ConeKind::Power, 3, 1, ""},
    {ConeKind::Power, 1, 2, "dimension 1 is below its 2 parameters"},
    {ConeKind::DualPower, 2, 1, ""},
    {ConeKind::DualPower, 2, 3, "dimension 2 is below its 3 parameters"},
    {ConeKind::Semidefinite, 1, 0, ""},
    {ConeKind::Semidefinite, 3, 0, ""},
    {ConeKind::Semidefinite, 10, 0, ""},
    {ConeKind::Semidefinite, 4, 0, "dimension 4 is not n(n+1)/2"},
};

}

TEST(KindTest, Dimensions)
{
    for (const Shape &shape : kShapes)
    {
        EXPECT_EQ(dimension_fault(shape.kind, shape.dimension, shape.parameters), shape.fault)
            << static_cast<int>(shape.kind);
    }
}
