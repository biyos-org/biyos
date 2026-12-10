#pragma once

#include <biyos/biyos.h>

namespace biyos::cli
{

class Interrupt
{
  public:
    explicit Interrupt(BIYOS_env *env);
    ~Interrupt();
    Interrupt(const Interrupt &) = delete;
    Interrupt &operator=(const Interrupt &) = delete;

  private:
    void (*previous_)(int);
};

}
