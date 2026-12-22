#=
Solves the Rosenbrock problem on the unit disk through JuMP.

Guide: The Julia package. =#

using Biyos
using JuMP

model = Model(Biyos.Optimizer)
@variable(model, x, start = -1.2)
@variable(model, y, start = 1.0)
@objective(model, Min, (1 - x)^2 + 100 * (y - x^2)^2)
@constraint(model, disk, x^2 + y^2 <= 1)
optimize!(model)

println("termination ", termination_status(model))
println("x ", round(value(x); digits = 4))
println("y ", round(value(y); digits = 4))
println("objective ", round(objective_value(model); digits = 4))
