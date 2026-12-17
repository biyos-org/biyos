using Biyos
using Biyos: LibBiyos
using Test

const OK = LibBiyos.BIYOS_OK
const SEED = LibBiyos.BIYOS_OPT_SEED

function message_of(f, arguments...)
    try
        f(arguments...)
    catch error
        return sprint(showerror, error)
    end
    return ""
end

@testset "Biyos" begin
    @testset "path" begin
        @test Biyos.library_path("given", "variable") == "given"
        @test Biyos.library_path(nothing, "variable") == "variable"
        message = message_of(Biyos.library_path, nothing, nothing)
        @test occursin("Biyos.set_library", message)
        @test occursin("BIYOS_LIBRARY", message)
    end

    @testset "version" begin
        @test Biyos.check_version(v"1.2.3", v"1.2.0") === nothing
        @test_throws ErrorException Biyos.check_version(v"1.3.0", v"1.2.0")
        @test_throws ErrorException Biyos.check_version(v"2.2.0", v"1.2.0")
        message = message_of(Biyos.check_version, v"1.3.0", v"1.2.0")
        @test occursin("1.3.0", message)
        @test occursin("1.2.0", message)
    end

    @testset "load" begin
        @test Biyos.library_version() == pkgversion(Biyos)
    end

    @testset "environment" begin
        env = Ref{Ptr{LibBiyos.BIYOS_env}}(C_NULL)
        @test LibBiyos.BIYOS_newenv(env) == OK
        @test env[] != C_NULL
        name = Ref{Cstring}()
        @test LibBiyos.BIYOS_getoptname(env[], SEED, name) == OK
        option = Ref{LibBiyos.BIYOS_int}()
        @test LibBiyos.BIYOS_getoptid(env[], unsafe_string(name[]), option) ==
              OK
        @test option[] == SEED
        @test LibBiyos.BIYOS_freeenv(env[]) == OK
    end
end
