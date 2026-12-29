[Mesh/file]
  type = FileMeshGenerator
  file = bar.msh
[]

[BCs]
  [left_x]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_x
  []
  [sym_y]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_y
  []
  [sym_z]
    type = DirichletBC
    boundary = left
    value = 0
    variable = disp_z
  []
  [Pressure]
    [gmp_load_2]
      boundary = right
      function = gmp_curve_1
      factor = 40000
    []
  []
[]

[Functions]
  [gmp_curve_1]
    type = PiecewiseLinear
    x = '0 2'
    y = '0 1'
  []
  [gmp_curve_3]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 1'
  []
  [gmp_cf_1]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 120'
  []
  [gmp_cf_2]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 -20'
  []
  [gmp_cf_3]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 30'
  []
  [gmp_curve_5]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 1'
  []
  [gmp_cf_4]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 -10'
  []
  [gmp_cf_5]
    type = PiecewiseLinear
    x = '2 4'
    y = '0 10'
  []
  [Ramp]
    type = PiecewiseLinear
    x = '0 2'
    y = '0 1'
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    block = concrete
    poissons_ratio = 0.2
    youngs_modulus = 30000000000
  []
  [thermal]
    type = ComputeThermalExpansionEigenstrain
    block = concrete
    eigenstrain_name = thermal_expansion
    stress_free_temperature = 293.15
    temperature = T
    thermal_expansion_coeff = 1e-05
  []
  [stress]
    type = ComputeLinearElasticStress
    block = concrete
  []
[]

[Outputs]
  [field_exodus]
    type = Exodus
    execute_on = 'initial timestep_end'
  []
  [history_csv]
    type = CSV
    execute_on = 'initial timestep_end'
  []
[]

[Executioner]
  type = Transient
  scheme = implicit-euler
  end_time = 6
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  num_steps = 30
  petsc_options_iname = -pc_type
  petsc_options_value = lu
  dt = 0.25
[]
[Controls/gmp_period_1]
  type = TimePeriod
  enable_objects = '*::gmp_load_2'
  start_time = 0
  end_time = 2
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_2]
  type = TimePeriod
  enable_objects = '*::gmp_load_4_cf_1'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_3]
  type = TimePeriod
  enable_objects = '*::gmp_load_4_cf_2'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_4]
  type = TimePeriod
  enable_objects = '*::gmp_load_4_cf_3'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_5]
  type = TimePeriod
  enable_objects = '*::gmp_load_6_couple_1'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_6]
  type = TimePeriod
  enable_objects = '*::gmp_load_6_couple_2'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]

[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = true
  block = concrete
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  save_in = 'resid_x resid_y resid_z'
  automatic_eigenstrain_names = true
[]

[AuxVariables]
  [resid_x]
  []
  [resid_y]
  []
  [resid_z]
  []
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 293.15
  []
[]

[Postprocessors]
  [left_reaction_x]
    type = NodalSum
    variable = resid_x
    boundary = left
  []
  [left_reaction_y]
    type = NodalSum
    variable = resid_y
    boundary = left
  []
  [left_reaction_z]
    type = NodalSum
    variable = resid_z
    boundary = left
  []
  [T_mean]
    type = ElementAverageValue
    execute_on = TIMESTEP_END
    variable = T
  []
  [ux_right]
    type = SideAverageValue
    boundary = right
    execute_on = TIMESTEP_END
    variable = disp_x
  []
  [sxx_mean]
    type = ElementAverageValue
    execute_on = TIMESTEP_END
    variable = stress_xx
  []
[]

[DiracKernels]
  [gmp_load_4_cf_1]
    type = FunctionDiracSource
    block = concrete
    function = gmp_cf_1
    point = '1 0.050000000000000003 0.050000000000000003'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
  [gmp_load_4_cf_2]
    type = FunctionDiracSource
    block = concrete
    function = gmp_cf_2
    point = '1 0.050000000000000003 0.050000000000000003'
    point_not_found_behavior = ERROR
    variable = disp_y
  []
  [gmp_load_4_cf_3]
    type = FunctionDiracSource
    block = concrete
    function = gmp_cf_3
    point = '1 0.050000000000000003 0.050000000000000003'
    point_not_found_behavior = ERROR
    variable = disp_z
  []
  [gmp_load_6_couple_1]
    type = FunctionDiracSource
    block = concrete
    function = gmp_cf_4
    point = '1 0.050000000000000003 0.050000000000000003'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
  [gmp_load_6_couple_2]
    type = FunctionDiracSource
    block = concrete
    function = gmp_cf_5
    point = '1 0 0.050000000000000003'
    point_not_found_behavior = ERROR
    variable = disp_x
  []
[]
