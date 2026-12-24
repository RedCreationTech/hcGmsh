# R10 生成输入摘录

[对应操作及时间段](verification.md) · 摘自两条定向巡览的生成器日志。只列本次核对的块，未包含完整材料、物理场和求解工况。

## 分析定义

复制 Loading 前的单步输入，见 R10-01～10。

```text
[Executioner]
  type = Transient
  scheme = implicit-euler
  start_time = 0
  end_time = 2
  solve_type = NEWTON
  line_search = bt
  automatic_scaling = true
  nl_rel_tol = 1e-9
  nl_abs_tol = 1e-8
  nl_max_its = 32
  num_steps = 100000
  dtmin = 0.001
  dtmax = 0.5
  petsc_options_iname = '-pc_type -pc_factor_mat_solver_type'
  petsc_options_value = 'lu mumps'
  [TimeStepper]
    type = IterationAdaptiveDT
    dt = 0.1
    optimal_iterations = 8
    iteration_window = 3
    growth_factor = 1.15
    cutback_factor = 0.5
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[BCs]
  [Fixed_x]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_x
  []
  [Fixed_y]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_y
  []
  [Fixed_z]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_z
  []
  [Pull]
    type = FunctionDirichletBC
    boundary = right
    function = cae_scaled_Pull
    variable = disp_x
  []
  [Pressure]
    [Press]
      boundary = ysym
      factor = 3.5
    []
  []
[]

[Kernels]
  [Weight]
    type = BodyForce
    block = concrete
    function = Ramp
    value = 12
    variable = disp_z
  []
[]

[Functions]
  [cae_scaled_Pull]
    type = PiecewiseLinear
    x = '0 1 2'
    y = '0 2 1'
  []
  [Ramp]
    type = PiecewiseLinear
    x = '0 1 2'
    y = '0 1 0.5'
  []
[]

[Times/field_output_times]
  type = TimeIntervalTimes
  start_time = 0
  end_time = 2
  time_interval = 0.25
[]

[AuxKernels]
  [DamageC]
    type = MaterialRealAux
    variable = DamageC
    property = DamageC
    block = 'concrete'
    execute_on = 'initial timestep_end'
  []
  [DamageT]
    type = MaterialRealAux
    variable = DamageT
    property = DamageT
    block = 'concrete'
    execute_on = 'initial timestep_end'
  []
[]

[Postprocessors]
  [right_reaction_x]
    type = NodalSum
    variable = resid_x
    boundary = right
  []
  [right_reaction_y]
    type = NodalSum
    variable = resid_y
    boundary = right
  []
  [right_reaction_z]
    type = NodalSum
    variable = resid_z
    boundary = right
  []
  [left_disp_avg]
    type = AverageNodalVariableValue
    variable = disp_x
    boundary = left
  []
[]
```

## 接触

面面接触切换为无摩擦之前的罚函数输入，见 R10-18～21。

```text
[Contact]
  [Pair]
    primary = Main
    secondary = Secondary
    model = coulomb
    formulation = penalty
    friction_coefficient = 0.28
    tangential_tolerance = 0.002
    penalty = 1e8
    normalize_penalty = true
  []
[]
```
