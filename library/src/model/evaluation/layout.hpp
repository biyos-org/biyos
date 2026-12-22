#pragma once

#include "core/numbers.hpp"
#include "expr/evaluation/hessian/elements.hpp"
#include "expr/sparsity/reach.hpp"
#include "model/evaluation/differences/patterns.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::evaluation
{

struct Layout
{
    struct Starts
    {
        std::vector<Offset> linear;
        std::vector<Offset> quadratic;
        std::vector<Offset> callbacks;
    };

    struct Slots
    {
        std::vector<Offset> quadratic;
        std::vector<Offset> tape;
        std::vector<Offset> callbacks;
    };

    Pattern pattern;
    Starts starts;
    Slots slots;
};

struct Entries
{
    std::vector<Entry> items;
    std::vector<Offset> starts;
};

Layout layout_of(const Model &model,
                 std::span<const Index> rooted,
                 const Pattern &tape,
                 std::span<const differences::Pairs> pairs);
void fill_linear(const Model &model, const Layout &layout, std::span<Real> coefficients);
Entries entries_of(const Model &model, std::span<const differences::Pairs> pairs);

}
