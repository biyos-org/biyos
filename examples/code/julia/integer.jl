#=
Solves a linear model with two integer variables by a tree search.

Guide: The Julia package. =#

using Biyos
using JuMP

model = Model(Biyos.Optimizer)
@variable(model, 0 <= x[1:2] <= 5, Int)
@constraint(model, 6x[1] + 4x[2] <= 24)
@constraint(model, x[1] + 2x[2] <= 6)
@objective(model, Max, 5x[1] + 4x[2])
optimize!(model)

println("termination ", termination_status(model))
println("claim ", get_attribute(model, Biyos.Claim()))
println("objective ", round(objective_value(model); digits = 2))
println("x ", Int.(value.(x)))
println("bound ", round(objective_bound(model); digits = 2))
println("nodes ", node_count(model))
