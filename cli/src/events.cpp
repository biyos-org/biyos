#include "events.hpp"

#include "errors.hpp"

#include <array>
#include <cstddef>
#include <cstdio>

namespace biyos::cli
{

namespace
{

constexpr std::array kKinds = {BIYOS_EVTKND_MSG, BIYOS_EVTKND_INV};

bool fits(Printer &printer, const BIYOS_event *evt, std::size_t &len)
{
    const BIYOS_status status = printer.format(evt, printer.line.size(), printer.line.data(), &len);
    return status == BIYOS_OK && len < printer.line.size();
}

void show(Printer &printer, const BIYOS_event *evt)
{
    std::size_t len = 0;
    if (!fits(printer, evt, len))
    {
        printer.line.resize(len + 1);
        if (!fits(printer, evt, len))
        {
            return;
        }
    }
    std::fwrite(printer.line.data(), 1, len, stderr);
    std::fputc('\n', stderr);
    if (BIYOS_getevtlvl(evt) == BIYOS_EVTLVL_ERR)
    {
        printer.error_shown = true;
    }
}

void print(const BIYOS_event *evt, void *data)
{
    try
    {
        show(*static_cast<Printer *>(data), evt);
    }
    catch (...)
    {
        return;
    }
}

}

Printer printer_for(bool json)
{
    return Printer{.format = json ? BIYOS_fmtjson : BIYOS_fmttext,
                   .line = {},
                   .error_shown = false};
}

void listen(BIYOS_env *env, Printer &printer, BIYOS_int level)
{
    for (const BIYOS_int kind : kKinds)
    {
        BIYOS_index idx = 0;
        ensure(BIYOS_addenvhook(env, print, &printer, kind, level, &idx));
    }
}

}
