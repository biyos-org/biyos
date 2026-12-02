#include "core/env/fault.hpp"

#include <cstddef>
#include <exception>
#include <mutex>

namespace biyos
{

void Fault::keep(std::size_t chunk) noexcept
{
    const std::lock_guard lock(mutex_);
    if (chunk < chunk_)
    {
        chunk_ = chunk;
        error_ = std::current_exception();
    }
}

void Fault::raise() const
{
    if (error_)
    {
        std::rethrow_exception(error_);
    }
}

}
