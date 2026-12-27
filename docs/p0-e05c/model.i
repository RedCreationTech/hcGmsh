[Mesh/file]
  type = FileMeshGenerator
  file = bar.msh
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
    thermal_expansion_coeff = 1e-5
  []
  [stress]
    type = ComputeLinearElasticStress
    block = concrete
  []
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
[]

[DiracKernels]
  [gmp_load_1_cf_1]
    type = ConstantPointSource
    block = concrete
    point = '1 0.05 0.05'
    point_not_found_behavior = ERROR
    value = 120
    variable = disp_x
  []
  [gmp_load_1_cf_2]
    type = ConstantPointSource
    block = concrete
    point = '1 0.05 0.05'
    point_not_found_behavior = ERROR
    value = -20
    variable = disp_y
  []
  [gmp_load_1_cf_3]
    type = ConstantPointSource
    block = concrete
    point = '1 0.05 0.05'
    point_not_found_behavior = ERROR
    value = 30
    variable = disp_z
  []
  [gmp_load_2_couple_1]
    type = ConstantPointSource
    block = concrete
    point = '1 0.05 0.05'
    point_not_found_behavior = ERROR
    value = -10
    variable = disp_x
  []
  [gmp_load_2_couple_2]
    type = ConstantPointSource
    block = concrete
    point = '1 0 0.05'
    point_not_found_behavior = ERROR
    value = 10
    variable = disp_x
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
  dt = 1
[]
[Controls/gmp_period_1]
  type = TimePeriod
  enable_objects = '*::gmp_load_1_cf_1'
  start_time = 0
  end_time = 2
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_2]
  type = TimePeriod
  enable_objects = '*::gmp_load_1_cf_2'
  start_time = 0
  end_time = 2
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_3]
  type = TimePeriod
  enable_objects = '*::gmp_load_1_cf_3'
  start_time = 0
  end_time = 2
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_4]
  type = TimePeriod
  enable_objects = '*::gmp_load_2_couple_1'
  start_time = 2
  end_time = 4
  execute_on = 'INITIAL TIMESTEP_END'
  reverse_on_false = true
  set_sync_times = true
[]
[Controls/gmp_period_5]
  type = TimePeriod
  enable_objects = '*::gmp_load_2_couple_2'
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
