#=
Solves a quadratic model through JuMP and prints what the solver claims.

Guide: The Julia package. =#

using Biyos
using JuMP

model = Model(Biyos.Optimizer)
@variable(model, x >= 0)
@variable(model, y >= 0)
@constraint(model, budget, x + y <= 2)
@objective(model, Min, (x - 1)^2 + (y - 2)^2)
optimize!(model)

println("termination ", termination_status(model))
println("claim ", get_attribute(model, Biyos.Claim()))
println("objective ", round(objective_value(model); digits = 4))
println("budget dual ", round(dual(budget); digits = 4))
