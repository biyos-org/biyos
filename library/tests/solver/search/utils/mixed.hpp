#pragma once

#include "core/numbers.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

inline constexpr Real kSlide = 8e-6;

struct Mixed
{
    struct Row
    {
        std::vector<Real> linear;
        std::vector<Real> squares;
        Real lower;
        Real upper;
    };

    std::vector<Variable> columns;
    std::vector<Real> linear;
    std::vector<Real> squares;
    std::vector<Row> rows;
    ObjectiveSense sense = ObjectiveSense::Minimize;
};

Variable integer(Real lower, Real upper) noexcept;
Variable binary() noexcept;
Mixed bowl();
Mixed sliding(Real slide = kSlide, Real price = 1.0);
Mixed bent();
Mixed stepped(Mixed mixed);
Mixed negated(Mixed mixed);
Model built(const Mixed &mixed);
Model relaxed(Model model, std::span<const Real> lower, std::span<const Real> upper);

}
