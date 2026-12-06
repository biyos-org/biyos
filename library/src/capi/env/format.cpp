#include "biyos/biyos.h"

#include "capi/env/event.hpp"
#include "capi/utils/firewall.hpp"
#include "capi/utils/text.hpp"
#include "core/events/format.hpp"

#include <cstddef>

using biyos::format_json;
using biyos::format_text;
using biyos::capi::guard;
using biyos::capi::write_text;

namespace
{

template <auto Formatter>
BIYOS_status formatted(const BIYOS_event *event,
                       char *buffer,
                       std::size_t capacity,
                       std::size_t *needed) noexcept
{
    if (event == nullptr)
    {
        return BIYOS_ERR_BADARG;
    }
    return guard([&] { write_text(Formatter(*event->core), capacity, buffer, needed); });
}

}

BIYOS_status BIYOS_fmttext(const BIYOS_event *evt, size_t cap, char *buf, size_t *len)
{
    return formatted<format_text>(evt, buf, cap, len);
}

BIYOS_status BIYOS_fmtjson(const BIYOS_event *evt, size_t cap, char *buf, size_t *len)
{
    return formatted<format_json>(evt, buf, cap, len);
}
