#include "linalg/dense/lapack.hpp"

#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/text/text.hpp"

#include <string>
#include <string_view>

namespace biyos::linalg
{

void check_arguments(Index info, std::string_view routine, std::string_view object)
{
    if (info < 0)
    {
        const std::string reason = std::string(routine) + " rejected argument " + text_of(-info);
        throw Error(ErrorKind::Internal, std::string(object), reason);
    }
}

}
