#pragma once

#include "programs.hpp"
#include "random.hpp"

#include <cstddef>

namespace biyos::test
{

Program random_program(Engine &engine, std::size_t size);

}
