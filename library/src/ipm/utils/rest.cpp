#include "ipm/utils/rest.hpp"

#include "core/numbers.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/globalize/globalize.hpp"

#include <cstddef>

namespace biyos::ipm
{

namespace
{

constexpr Index kSteps = 2;

}

void Rest::watch(const stopping::Errors &errors) noexcept
{
    for (std::size_t k = 0; k < errors.size(); ++k)
    {
        if (errors[k] < (1.0 - kArmijo) * least_[k])
        {
            least_[k] = errors[k];
            steps_ = 0;
        }
    }
}

void Rest::note(bool silent) noexcept
{
    if (!silent)
    {
        clear();
        return;
    }
    ++steps_;
}

bool Rest::reached() const noexcept
{
    return steps_ >= kSteps;
}

void Rest::clear() noexcept
{
    least_ = kUnseen;
    steps_ = 0;
}

}
