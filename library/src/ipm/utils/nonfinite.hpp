#pragma once

#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"

#include <optional>
#include <string>

namespace biyos::ipm
{

std::optional<std::string> nonfinite(const Form &form, const Values &values);
bool all_finite(const Iterate &iterate) noexcept;

}
