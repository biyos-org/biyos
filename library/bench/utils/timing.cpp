#include "utils/timing.hpp"

#include "core/timing/timer.hpp"

#include <chrono>

namespace biyos::bench
{

double seconds_of(const TimingTree &tree)
{
    std::chrono::duration<double> seconds{0.0};
    for (const TimingTree::Node &node : tree.nodes())
    {
        if (node.parent == TimingTree::kNone)
        {
            seconds += node.wall;
        }
    }
    return seconds.count();
}

}
