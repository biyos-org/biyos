#pragma once

#include "core/events/events.hpp"

#include <string>
#include <string_view>

namespace biyos
{

std::string format_text(const Event &event);
std::string format_json(const Event &event);
void append_quoted(std::string &line, std::string_view text);

}
