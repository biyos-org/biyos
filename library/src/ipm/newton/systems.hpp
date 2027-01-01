#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/products.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::ipm::newton
{

struct AugmentedSystem
{
    Entries hessian;
    Entries jacobian;
    Entries members;
    Entries scaling;
    Entries diagonal;
    linalg::Pattern pattern;
    std::vector<std::int8_t> signs;
};

struct NormalSystem
{
    Entries slacks;
    Entries shifts;
    Entries border;
    linalg::Pattern pattern;
    std::vector<std::int8_t> signs;
};

AugmentedSystem augmented_system(const Form &form, Entries scaling);
NormalSystem normal_system(const linalg::Columns &jacobian,
                           std::span<const Index> members,
                           Entries border,
                           Index width,
                           Products &products);

}
