#include "ipm/globalize/unguarded.hpp"

#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

namespace biyos::ipm
{

Accepted Unguarded::do_accept(const Iterate &, const Iterate &, Lengths lengths)
{
    return {.lengths = lengths, .trials = 1};
}

}
