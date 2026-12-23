#pragma once

#include "linalg/lu/elimination/elimination.hpp"

namespace biyos::linalg::lu
{

Room singleton_columns(Elimination &elimination);
Room singleton_rows(Elimination &elimination);

}
