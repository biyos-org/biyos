#pragma once

#include <cstddef>
#include <exception>
#include <limits>
#include <mutex>

namespace biyos
{

class Fault
{
  public:
    void keep(std::size_t chunk) noexcept;
    void raise() const;

  private:
    std::mutex mutex_;
    std::size_t chunk_ = (std::numeric_limits<std::size_t>::max)();
    std::exception_ptr error_;
};

}
