#include "timed.hpp"

#include "core/timing/timer.hpp"

#include <cstddef>
#include <string_view>

namespace biyos::test
{

bool under(const TimingTree &tree, std::size_t at, std::string_view name)
{
    for (std::size_t up = tree.nodes()[at].parent; up != TimingTree::kNone;
         up = tree.nodes()[up].parent)
    {
        if (tree.nodes()[up].name == name)
        {
            return true;
        }
    }
    return false;
}

}
