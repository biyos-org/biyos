#include "ipm/globalize/unguarded.hpp"

#include "core/numbers.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/step/step.hpp"

#include <optional>

namespace biyos::ipm
{

void Unguarded::do_prepare(const Setup &) {}

std::optional<Accepted> Unguarded::do_accept(Trial &, Lengths lengths, Real)
{
    return Accepted{.lengths = lengths, .trials = 1, .kind = Acceptance::None};
}

void Unguarded::do_reset() noexcept {}

}
