#pragma once

#include "core/bricks/registry.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"

#include <string_view>

namespace biyos::ipm
{

std::string_view kkt_of(const Registry &registry,
                        const Lookup &lookup,
                        const Form &form,
                        Timing timing);

}
