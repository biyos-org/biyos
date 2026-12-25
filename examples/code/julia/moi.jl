#=
Solves a quadratic model through MathOptInterface, without JuMP.

Guide: The Julia package. =#

using Biyos
import MathOptInterface as MOI

model = Biyos.Optimizer()
nonnegative = MOI.GreaterThan(0.0)
x, _ = MOI.add_constrained_variable(model, nonnegative)
y, _ = MOI.add_constrained_variable(model, nonnegative)
budget = MOI.add_constraint(model, 1.0x + 1.0y, MOI.LessThan(2.0))
distance = 1.0x * x + 1.0y * y - 2.0x - 4.0y + 5.0
MOI.set(model, MOI.ObjectiveSense(), MOI.MIN_SENSE)
MOI.set(model, MOI.ObjectiveFunction{typeof(distance)}(), distance)
MOI.optimize!(model)

objective = MOI.get(model, MOI.ObjectiveValue())
multiplier = MOI.get(model, MOI.ConstraintDual(), budget)
println("termination ", MOI.get(model, MOI.TerminationStatus()))
println("claim ", MOI.get(model, Biyos.Claim()))
println("objective ", round(objective; digits = 4))
println("budget dual ", round(multiplier; digits = 4))
