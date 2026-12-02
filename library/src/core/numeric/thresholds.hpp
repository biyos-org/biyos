#pragma once

#include "core/options/options.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace biyos
{

inline constexpr std::array kThresholds{Option::ScaleRuizTol,
                                        Option::PivotThresholdU,
                                        Option::PivotThresholdSmall,
                                        Option::PivotQuasidefiniteDelta,
                                        Option::RefineTarget,
                                        Option::FdNoise};

constexpr std::size_t slot_of(Option option) noexcept
{
    return static_cast<std::size_t>(std::ranges::find(kThresholds, option) - kThresholds.begin());
}

}
