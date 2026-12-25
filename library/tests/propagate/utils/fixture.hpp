#pragma once

#include "core/env/env.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "propagate/fbbt.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

namespace biyos::test
{

using Linear = std::vector<LinearTerm>;
using Quadratic = std::vector<QuadraticTerm>;

struct Box
{
    std::vector<Real> lower;
    std::vector<Real> upper;
};

Variable continuous(Real lower, Real upper) noexcept;
Variable integer(Real lower, Real upper) noexcept;
Box box_of(const Model &model);
Index add_function(Model &model, Real constant, const Linear &linear, const Quadratic &quadratic);
Index add_expression(Model &model, Offset root, const Linear &linear);
void add_row(Model &model, Index function, Real lower, Real upper);
std::string field_of(const Event &event, std::string_view name);

class FbbtTest : public testing::Test
{
  protected:
    void SetUp() override;

    propagate::Tightening tighten(const Model &model, Box &box, const Deadline *deadline = nullptr);
    void set_passes(int passes);
    Tolerances tolerances() const;

    Env env_;
    TimingTree tree_;
    std::vector<Event> iterations_;
    std::vector<Event> messages_;
};

}
