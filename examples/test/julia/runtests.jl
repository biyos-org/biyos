using Test

const PRINTED = Dict(
    "jump" => [
        "termination LOCALLY_SOLVED",
        "claim local",
        "objective 0.5",
        "budget dual -1.0",
    ],
)

const FOLDER = only(ARGS)

function printed_by(name)
    path = joinpath(FOLDER, "$name.jl")
    project = Base.active_project()
    return readlines(`$(Base.julia_cmd()) --project=$project $path`)
end

@testset "examples" begin
    files = readdir(FOLDER)
    @test Set(first.(splitext.(files))) == keys(PRINTED)
    @testset "$name" for (name, lines) in PRINTED
        @test printed_by(name) == lines
    end
end
