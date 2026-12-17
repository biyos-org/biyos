#pragma once

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstdint>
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

AugmentedSystem augmented_system(const Form &form, Entries scaling);

}
