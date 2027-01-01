#include "linalg/front/turns.hpp"

#include "core/numbers.hpp"
#include "linalg/front/window.hpp"

namespace biyos::linalg
{

void Turns::start(Index own)
{
    own_ = own;
    tried_ = 0;
}

Index Turns::next(const Window &window)
{
    while (tried_ < own_)
    {
        const Index column = tried_;
        ++tried_;
        if (window.place_of(column) >= window.first())
        {
            return column;
        }
    }
    return kNone;
}

}
