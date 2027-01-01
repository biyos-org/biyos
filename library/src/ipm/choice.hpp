#pragma once

#include "core/bricks/registry.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"

#include <string_view>

namespace biyos::ipm
{

struct Choice
{
    std::string_view kkt;
    std::string_view rule;
    Real normal = 0.0;
    Real augmented = 0.0;
};

Choice choice_of(const Registry &registry,
                 const Lookup &lookup,
                 const Form &form,
                 const Blocks &blocks,
                 Timing timing);

std::string_view kkt_of(const Registry &registry,
                        const Lookup &lookup,
                        const Form &form,
                        Timing timing);

}
