#pragma once

#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/factor/factor.hpp"
#include "model/model.hpp"
#include "relax/extended/columns.hpp"
#include "relax/prover.hpp"

#include <array>
#include <vector>

namespace biyos::relax
{

inline constexpr Index kNoRow = -1;

struct Line
{
    Index source;
    Sides sides;
    std::vector<QuadraticTerm> kept;
    Form form;
};

struct Held
{
    Index lower = kNoRow;
    Index upper = kNoRow;
};

struct Product
{
    Index row;
    Index column;
    Index result;
    Sides sides;
    Index first;
};

struct Slots
{
    std::array<Offset, 2> factors;
    Offset result;
};

struct Block
{
    Index curve = kNoRow;
    Index secant = kNoRow;
    std::array<Index, 2> below{kNoRow, kNoRow};
    std::array<Index, 2> above{kNoRow, kNoRow};
    Index end;
    Slots slots;
};

struct Layout
{
    Columns columns;
    std::vector<Line> rows;
    std::vector<Line> objectives;
    std::vector<Held> held;
    std::vector<Product> products;
};

bool is_square(const Product &product) noexcept;
Block block_of(const Product &product) noexcept;
Index rows_of(const Product &product) noexcept;
Layout layout_of(const Model &model,
                 linalg::LinearSolver &solver,
                 Timing timing,
                 const Deadline *deadline = nullptr);

}
