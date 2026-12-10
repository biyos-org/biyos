#pragma once

#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/events/stream.hpp"
#include "core/options/lookup.hpp"
#include "core/options/settings.hpp"
#include "io/nl/sol/sol.hpp"
#include "model/model.hpp"

#include <array>
#include <string_view>

namespace biyos
{

enum class FileFormat
{
    Mps = BIYOS_FILEFMT_MPS,
    FixedMps = BIYOS_FILEFMT_FIXMPS,
    Nl = BIYOS_FILEFMT_NL,
    Bys = BIYOS_FILEFMT_BYS,
    Cbf = BIYOS_FILEFMT_CBF,
};

inline constexpr std::array kFormats{
    FileFormat::Mps,
    FileFormat::FixedMps,
    FileFormat::Nl,
    FileFormat::Bys,
    FileFormat::Cbf,
};

FileFormat find_format(int id);
Model read_file(Env &env, std::string_view path, FileFormat format);
void write_file(Stream stream,
                const Model &model,
                const Settings &settings,
                std::string_view path,
                FileFormat format);
void write_sol(Stream stream,
               const Model &model,
               const nl::Solution &solution,
               std::string_view path);
Model read_reproducer(Env &env, Settings &settings, std::string_view path);
void write_reproducer(Stream stream,
                      const Model &model,
                      const Lookup &lookup,
                      std::string_view path);

}
