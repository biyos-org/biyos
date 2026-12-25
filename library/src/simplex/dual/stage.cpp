#include "simplex/dual/stage.hpp"

namespace biyos::simplex::dual
{

Stage stage_of(const Form &form) noexcept
{
    return {.bounds = form.bounds,
            .constants = form.constants,
            .objective = form.objective.constant};
}

}
