#pragma once

#include <string>

namespace biyos::capi
{

template <typename Table> struct Bound
{
    Table table;
    void *data;
    std::string label;
};

}
