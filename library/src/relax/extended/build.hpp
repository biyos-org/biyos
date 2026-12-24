#pragma once

#include "model/model.hpp"
#include "relax/extended/layout.hpp"

namespace biyos::relax
{

Model model_of(const Model &user, const Layout &layout);

}
