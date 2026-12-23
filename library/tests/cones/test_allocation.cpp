#include "allocations.hpp"
#include "cones/cone.hpp"
#include "core/numbers.hpp"
#include "points.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>

namespace
{

using biyos::to_size;
using biyos::cones::Cone;
using biyos::test::allocations;
using biyos::test::drawn;
using biyos::test::Engine;
using biyos::test::interior_of;
using biyos::test::kShapes;
using biyos::test::Reals;
using biyos::test::Shape;

struct Buffers
{
    Reals u;
    Reals du;
    Reals g;
    Reals h;
    Reals scratch;
};

void exercise(const Cone &cone, Buffers &buffers)
{
    cone.interior(buffers.u, buffers.scratch);
    cone.barrier(buffers.u, buffers.scratch);
    cone.gradient(buffers.u, buffers.g, buffers.scratch);
    cone.hessian(buffers.u, buffers.h, buffers.scratch);
    cone.inverse_hessian(buffers.u, buffers.h, buffers.scratch);
    cone.axis(buffers.g);
    cone.margin(buffers.u, buffers.scratch);
    cone.step(buffers.u, buffers.du, 1.0, buffers.scratch);
    cone.conjugate(buffers.u, buffers.g, buffers.scratch);
}

}

TEST(AllocationTest, Geometry)
{
    for (const Shape &shape : kShapes)
    {
        const std::unique_ptr<Cone> cone = biyos::cones::make(shape.kind, shape.dimension);
        Engine engine(1);
        const std::size_t n = to_size(shape.dimension);
        Buffers buffers{.u = interior_of(shape, engine),
                        .du = drawn(shape.dimension, engine),
                        .g = Reals(n),
                        .h = Reals(n * n),
                        .scratch = Reals(to_size(cone->scratch_size()))};
        const std::size_t before = allocations();
        exercise(*cone, buffers);
        EXPECT_EQ(allocations(), before) << static_cast<int>(shape.kind);
    }
}
