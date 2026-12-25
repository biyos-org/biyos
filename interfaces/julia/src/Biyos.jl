"""
Julia interface to the biyos solver library. `Biyos.LibBiyos` holds the C API
under its C names.
"""
module Biyos

using MathOptInterface
using Preferences: @load_preference, @set_preferences!

const MOI = MathOptInterface

const PREFERENCE = "libbiyos"
const VARIABLE = "BIYOS_LIBRARY"

libbiyos::String = ""

include("LibBiyos.jl")
include("events.jl")
include("interrupt.jl")
include("MOI/nonlinear/callback.jl")
include("MOI/optimizer.jl")
include("MOI/sets.jl")
include("MOI/functions.jl")
include("MOI/variables.jl")
include("MOI/constraints.jl")
include("MOI/objective.jl")
include("MOI/nonlinear/expressions.jl")
include("MOI/nonlinear/block.jl")
include("MOI/complements.jl")
include("MOI/solve.jl")
include("MOI/results.jl")
include("MOI/options.jl")
include("MOI/attributes/names.jl")
include("MOI/attributes/starts.jl")

"""
    set_library(path)

Record `path` as the biyos library to load, in the `libbiyos` preference of the
active project. It takes effect the next time Julia loads `Biyos`.
"""
function set_library(path::AbstractString)
    @set_preferences!(PREFERENCE => String(path))
    return nothing
end

"""
    library_path(preference, variable)

The library to load: the `libbiyos` preference when set, else the
`BIYOS_LIBRARY` environment variable.
"""
function library_path(preference, variable)
    if preference !== nothing
        return preference
    end
    if variable !== nothing
        return variable
    end
    error(
        "no biyos library: set the `$PREFERENCE` preference with " *
        "`Biyos.set_library(path)` or the `$VARIABLE` environment variable",
    )
end

"""
    check_version(library, package)

Throw unless the library and the package versions share their major and minor
numbers.
"""
function check_version(library::VersionNumber, package::VersionNumber)
    if (library.major, library.minor) != (package.major, package.minor)
        error("biyos library $library does not match Biyos.jl $package")
    end
    return nothing
end

"""
    library_version()

The version of the loaded biyos library.
"""
function library_version()
    major = Ref{LibBiyos.BIYOS_int}()
    minor = Ref{LibBiyos.BIYOS_int}()
    patch = Ref{LibBiyos.BIYOS_int}()
    LibBiyos.BIYOS_version(major, minor, patch)
    return VersionNumber(major[], minor[], patch[])
end

function __init__()
    preference = @load_preference(PREFERENCE, nothing)
    global libbiyos = library_path(preference, get(ENV, VARIABLE, nothing))
    check_version(library_version(), pkgversion(Biyos))
    return nothing
end

end
