using Test

const PRINTED = Dict(
    "integer" => [
        "termination OPTIMAL",
        "claim global",
        "objective 20.0",
        "x [4, 0]",
        "bound 20.0",
        "nodes 5",
    ],
    "jump" => [
        "termination LOCALLY_SOLVED",
        "claim local",
        "objective 0.5",
        "budget dual -1.0",
    ],
    "moi" => [
        "termination LOCALLY_SOLVED",
        "claim local",
        "objective 0.5",
        "budget dual -1.0",
    ],
    "nonlinear" => [
        "termination LOCALLY_SOLVED",
        "x 0.7864",
        "y 0.6177",
        "objective 0.0457",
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
