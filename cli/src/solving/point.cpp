#include "solving/point.hpp"

#include "errors.hpp"
#include "solving/text.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

namespace biyos::cli
{

namespace
{

struct Block
{
    const char *kind;
    BIYOS_status (*count)(const BIYOS_model *mdl, BIYOS_index *n);
    BIYOS_status (*values)(const BIYOS_result *res,
                           BIYOS_index beg,
                           BIYOS_index end,
                           BIYOS_real *val);
    BIYOS_status (*names)(const BIYOS_model *mdl,
                          BIYOS_index beg,
                          BIYOS_index end,
                          const char **name);
};

constexpr std::array kBlocks = {
    Block{.kind = "x",
          .count = BIYOS_getnvar,
          .values = BIYOS_getresxrg,
          .names = BIYOS_getvarnamerg},
    Block{.kind = "conmul",
          .count = BIYOS_getncon,
          .values = BIYOS_getresconmulrg,
          .names = BIYOS_getconnamerg},
    Block{.kind = "varmul",
          .count = BIYOS_getnvar,
          .values = BIYOS_getresvarmulrg,
          .names = BIYOS_getvarnamerg},
};

struct FileClose
{
    void operator()(std::FILE *file) const { std::fclose(file); }
};

using File = std::unique_ptr<std::FILE, FileClose>;

void write_block(std::FILE *file,
                 const BIYOS_model *mdl,
                 const BIYOS_result *res,
                 const Block &block)
{
    BIYOS_index n = 0;
    ensure(block.count(mdl, &n));
    std::vector<BIYOS_real> values(static_cast<std::size_t>(n));
    std::vector<const char *> names(static_cast<std::size_t>(n));
    ensure(block.values(res, 0, n, values.data()));
    ensure(block.names(mdl, 0, n, names.data()));
    for (std::size_t at = 0; at < values.size(); ++at)
    {
        std::fprintf(file,
                     "%s %zu %s %s\n",
                     block.kind,
                     at,
                     number_text(values[at]).c_str(),
                     names[at]);
    }
}

std::runtime_error unwritable(const std::string &path)
{
    return std::runtime_error("cannot write '" + path + "'");
}

}

void write_point(const BIYOS_model *mdl, const BIYOS_result *res, const std::string &path)
{
    File file(std::fopen(path.c_str(), "w"));
    if (!file)
    {
        throw unwritable(path);
    }
    for (const Block &block : kBlocks)
    {
        write_block(file.get(), mdl, res, block);
    }
    const bool failed = std::ferror(file.get()) != 0;
    if (std::fclose(file.release()) != 0 || failed)
    {
        throw unwritable(path);
    }
}

}
