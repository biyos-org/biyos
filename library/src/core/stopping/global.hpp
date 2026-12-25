#pragma once

#include "core/env/status.hpp"
#include "core/stopping/stopping.hpp"

namespace biyos::stopping
{

Preset global_preset() noexcept;
void restrain(Report &report, Claim most) noexcept;

}
