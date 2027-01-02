#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/matrix.hpp"

#include <span>

namespace biyos::test
{

struct Twig
{
    Index columns;
    Index weak;
    Index below;
    Real pivot;
};

struct Grove
{
    std::span<const Twig> twigs;
    Index root;
};

linalg::Matrix groves(std::span<const Grove> shapes);

}
