[BCs]
  [left_x_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_x_f
  []
  [sym_y_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_y_f
  []
  [sym_z_f]
    type = DirichletBC
    boundary = gmp_side_2
    value = 0
    variable = disp_z_f
  []
  [Pressure]
    [Press]
      boundary = gmp_side_1
      function = Ramp
      factor = 78.948115139661
      use_displaced_mesh = false
      displacements = 'disp_x disp_y disp_z'
    []
  []
[]

[Functions]
  [Ramp]
    type = PiecewiseLinear
    x = '0 2'
    y = '0 1'
  []
[]

[Variables]
  [disp_x]
    order = SECOND
    block = Curved
  []
  [disp_y]
    order = SECOND
    block = Curved
  []
  [disp_z]
    order = SECOND
    block = Curved
  []
  [disp_x_f]
    order = FIRST
    block = Flat
  []
  [disp_y_f]
    order = FIRST
    block = Flat
  []
  [disp_z_f]
    order = FIRST
    block = Flat
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    block = 'Curved Flat'
    poissons_ratio = 0.2
    youngs_modulus = 30000000000
  []
  [thermal]
    type = ComputeThermalExpansionEigenstrain
    block = 'Curved Flat'
    eigenstrain_name = thermal_expansion
    stress_free_temperature = 293.15
    temperature = T
    thermal_expansion_coeff = 1e-05
  []
  [stress]
    type = ComputeLinearElasticStress
    block = 'Curved Flat'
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
  end_time = 2
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  num_steps = 10
  petsc_options_iname = '-pc_type -pc_factor_mat_solver_type'
  petsc_options_value = 'lu mumps'
  dt = 1
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Physics/SolidMechanics/QuasiStatic]
  displacements = 'disp_x disp_y disp_z'
  add_variables = false
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = false
  block = Curved
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  automatic_eigenstrain_names = true
  displacements = 'disp_x disp_y disp_z'
  save_in = 'resid_x resid_y resid_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid_f]
  add_variables = false
  block = Flat
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  automatic_eigenstrain_names = true
  displacements = 'disp_x_f disp_y_f disp_z_f'
  save_in = 'resid_x_f resid_y_f resid_z_f'
[]

[AuxVariables]
  [resid_x]
    order = SECOND
    block = Curved
  []
  [resid_y]
    order = SECOND
    block = Curved
  []
  [resid_z]
    order = SECOND
    block = Curved
  []
  [resid_x_f]
    order = FIRST
    block = Flat
  []
  [resid_y_f]
    order = FIRST
    block = Flat
  []
  [resid_z_f]
    order = FIRST
    block = Flat
  []
  [gmp_q_owner]
    order = SECOND
    block = Curved
    initial_condition = 1
  []
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 293.15
  []
[]

[Postprocessors]
  [support_x_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_x_f
  []
  [support_y_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_y_f
  []
  [support_z_f]
    type = NodalSum
    boundary = gmp_side_2
    variable = resid_z_f
  []
  [gmp_id_0]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_0
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_20]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_20
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_37]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_37
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_53]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_53
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_36]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_36
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_1]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_1
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_21]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_21
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_64]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_64
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_2]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_2
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_3]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_3
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_38]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_38
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_8]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_8
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_11]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_11
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_9]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_9
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_10]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_10
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_24]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_24
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_25]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_25
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_26]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_26
    execute_on = INITIAL
    outputs = none
  []
  [Fixed_reaction_x]
    type = SumPostprocessor
    values = 'support_x_f'
  []
  [Fixed_reaction_y]
    type = SumPostprocessor
    values = 'support_y_f'
  []
  [Fixed_reaction_z]
    type = SumPostprocessor
    values = 'support_z_f'
  []
[]

[UserObjects/gmp_tie_find_0]
  type = NearestNodeNumberUO
  point = '0 0 0.125'
  boundary = gmp_shared
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_0]
  type = Terminator
  expression = 'gmp_id_0!=0'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 0'
[]
[Constraints/gmp_continuity_x_0]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '0'
  secondary_node_ids = 0
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_y_0]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '0'
  secondary_node_ids = 0
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_z_0]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '0'
  secondary_node_ids = 0
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_20]
  type = NearestNodeNumberUO
  point = '1 0 -0.125'
  boundary = gmp_shared
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_20]
  type = Terminator
  expression = 'gmp_id_20!=20'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 20'
[]
[UserObjects/gmp_tie_find_37]
  type = NearestNodeNumberUO
  point = '0.375 0.375 0.0078125'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_37]
  type = Terminator
  expression = 'gmp_id_37!=37'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 37'
[]
[UserObjects/gmp_tie_find_53]
  type = NearestNodeNumberUO
  point = '1 0.375 -0.03125'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_53]
  type = Terminator
  expression = 'gmp_id_53!=53'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 53'
[]
[UserObjects/gmp_tie_find_36]
  type = NearestNodeNumberUO
  point = '0.375 0 0.03125'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_36]
  type = Terminator
  expression = 'gmp_id_36!=36'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 36'
[]
[UserObjects/gmp_tie_find_1]
  type = NearestNodeNumberUO
  point = '0.5 0 0'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_1]
  type = Terminator
  expression = 'gmp_id_1!=1'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 1'
[]
[Constraints/gmp_tie_x_1]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '20 37 53 36'
  secondary_node_ids = 1
  weights = '0.19999999999999973 3.3021050053116878e-22 8.2552625132792054e-23 0.80000000000000027'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_1]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '20 37 53 36'
  secondary_node_ids = 1
  weights = '0.19999999999999973 3.3021050053116878e-22 8.2552625132792054e-23 0.80000000000000027'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_1]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '20 37 53 36'
  secondary_node_ids = 1
  weights = '0.19999999999999973 3.3021050053116878e-22 8.2552625132792054e-23 0.80000000000000027'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_21]
  type = NearestNodeNumberUO
  point = '1 1 0.125'
  boundary = gmp_shared
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_21]
  type = Terminator
  expression = 'gmp_id_21!=21'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 21'
[]
[UserObjects/gmp_tie_find_64]
  type = NearestNodeNumberUO
  point = '0.375 1 -0.03125'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_64]
  type = Terminator
  expression = 'gmp_id_64!=64'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 64'
[]
[UserObjects/gmp_tie_find_2]
  type = NearestNodeNumberUO
  point = '0.5 1 0'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_2]
  type = Terminator
  expression = 'gmp_id_2!=2'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 2'
[]
[Constraints/gmp_tie_x_2]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '21 37 53 64'
  secondary_node_ids = 2
  weights = '0.19999999999999929 1.0118073252748644e-21 2.5295183131871498e-22 0.80000000000000071'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_2]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '21 37 53 64'
  secondary_node_ids = 2
  weights = '0.19999999999999929 1.0118073252748644e-21 2.5295183131871498e-22 0.80000000000000071'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_2]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '21 37 53 64'
  secondary_node_ids = 2
  weights = '0.19999999999999929 1.0118073252748644e-21 2.5295183131871498e-22 0.80000000000000071'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_3]
  type = NearestNodeNumberUO
  point = '0 1 -0.125'
  boundary = gmp_shared
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_3]
  type = Terminator
  expression = 'gmp_id_3!=3'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 3'
[]
[Constraints/gmp_continuity_x_3]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '3'
  secondary_node_ids = 3
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_y_3]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '3'
  secondary_node_ids = 3
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_z_3]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '3'
  secondary_node_ids = 3
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_38]
  type = NearestNodeNumberUO
  point = '0 0.375 0.03125'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_38]
  type = Terminator
  expression = 'gmp_id_38!=38'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 38'
[]
[UserObjects/gmp_tie_find_8]
  type = NearestNodeNumberUO
  point = '0.25 0 0.0625'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_8]
  type = Terminator
  expression = 'gmp_id_8!=8'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 8'
[]
[Constraints/gmp_tie_x_8]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '0 38 37 36'
  secondary_node_ids = 8
  weights = '0.33333333333333481 0 0 0.66666666666666585'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_8]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '0 38 37 36'
  secondary_node_ids = 8
  weights = '0.33333333333333481 0 0 0.66666666666666585'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_8]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '0 38 37 36'
  secondary_node_ids = 8
  weights = '0.33333333333333481 0 0 0.66666666666666585'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_11]
  type = NearestNodeNumberUO
  point = '0 0.5 0'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_11]
  type = Terminator
  expression = 'gmp_id_11!=11'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 11'
[]
[Constraints/gmp_tie_x_11]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '3 38 37 64'
  secondary_node_ids = 11
  weights = '0.19999999999999973 0.80000000000000027 3.2954875604112635e-22 8.2387189010281446e-23'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_11]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '3 38 37 64'
  secondary_node_ids = 11
  weights = '0.19999999999999973 0.80000000000000027 3.2954875604112635e-22 8.2387189010281446e-23'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_11]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '3 38 37 64'
  secondary_node_ids = 11
  weights = '0.19999999999999973 0.80000000000000027 3.2954875604112635e-22 8.2387189010281446e-23'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_9]
  type = NearestNodeNumberUO
  point = '0.5 0.5 0'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_9]
  type = Terminator
  expression = 'gmp_id_9!=9'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 9'
[]
[Constraints/gmp_tie_x_9]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '21 37 53 64'
  secondary_node_ids = 9
  weights = '0.040000000000000029 0.6399999999999999 0.16000000000000003 0.16000000000000003'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_9]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '21 37 53 64'
  secondary_node_ids = 9
  weights = '0.040000000000000029 0.6399999999999999 0.16000000000000003 0.16000000000000003'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_9]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '21 37 53 64'
  secondary_node_ids = 9
  weights = '0.040000000000000029 0.6399999999999999 0.16000000000000003 0.16000000000000003'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_10]
  type = NearestNodeNumberUO
  point = '0.25 1 -0.0625'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_10]
  type = Terminator
  expression = 'gmp_id_10!=10'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 10'
[]
[Constraints/gmp_tie_x_10]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '3 38 37 64'
  secondary_node_ids = 10
  weights = '0.3333333333333372 0 0 0.66666666666666397'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_10]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '3 38 37 64'
  secondary_node_ids = 10
  weights = '0.3333333333333372 0 0 0.66666666666666397'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_10]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '3 38 37 64'
  secondary_node_ids = 10
  weights = '0.3333333333333372 0 0 0.66666666666666397'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_x_20]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '20'
  secondary_node_ids = 20
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_y_20]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '20'
  secondary_node_ids = 20
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_z_20]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '20'
  secondary_node_ids = 20
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_x_21]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '21'
  secondary_node_ids = 21
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_y_21]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '21'
  secondary_node_ids = 21
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_continuity_z_21]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '21'
  secondary_node_ids = 21
  weights = '1'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_24]
  type = NearestNodeNumberUO
  point = '0.75 0 -0.0625'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_24]
  type = Terminator
  expression = 'gmp_id_24!=24'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 24'
[]
[Constraints/gmp_tie_x_24]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '20 37 53 36'
  secondary_node_ids = 24
  weights = '0.60000000000000042 0 0 0.3999999999999998'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_24]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '20 37 53 36'
  secondary_node_ids = 24
  weights = '0.60000000000000042 0 0 0.3999999999999998'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_24]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '20 37 53 36'
  secondary_node_ids = 24
  weights = '0.60000000000000042 0 0 0.3999999999999998'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_25]
  type = NearestNodeNumberUO
  point = '1 0.5 0'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_25]
  type = Terminator
  expression = 'gmp_id_25!=25'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 25'
[]
[Constraints/gmp_tie_x_25]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '21 37 53 64'
  secondary_node_ids = 25
  weights = '0.19999999999999929 1.014454303235034e-21 0.80000000000000071 2.5361357580875736e-22'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_25]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '21 37 53 64'
  secondary_node_ids = 25
  weights = '0.19999999999999929 1.014454303235034e-21 0.80000000000000071 2.5361357580875736e-22'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_25]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '21 37 53 64'
  secondary_node_ids = 25
  weights = '0.19999999999999929 1.014454303235034e-21 0.80000000000000071 2.5361357580875736e-22'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_26]
  type = NearestNodeNumberUO
  point = '0.75 1 0.0625'
  boundary = Upper
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_26]
  type = Terminator
  expression = 'gmp_id_26!=26'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 26'
[]
[Constraints/gmp_tie_x_26]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '21 37 53 64'
  secondary_node_ids = 26
  weights = '0.60000000000000098 0 0 0.39999999999999936'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_26]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '21 37 53 64'
  secondary_node_ids = 26
  weights = '0.60000000000000098 0 0 0.39999999999999936'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_26]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '21 37 53 64'
  secondary_node_ids = 26
  weights = '0.60000000000000098 0 0 0.39999999999999936'
  formulation = kinematic
  penalty = 3e10
[]

[Mesh]
  [file]
    type = FileMeshGenerator
    file = bar.msh
  []
  [gmp_geometry]
    type = ElementOrderConversionGenerator
    input = file
    conversion_type = SECOND_ORDER_NONFULL
  []
  [gmp_side_1]
    input = gmp_geometry
    type = ParsedGenerateSideset
    combinatorial_geometry = 1
    included_subdomains = Curved
    included_boundaries = Roof
    new_sideset_name = gmp_side_1
  []
  [gmp_side_2]
    input = gmp_side_1
    type = ExtraNodesetGenerator
    coord = '0 0 -1;0.375 0 -1;1 0 -1;0 0.375 -1;0.375 0.375 -1;1 0.375 -1;0 1 -1;0.375 1 -1;1 1 -1'
    new_boundary = gmp_side_2
  []
  [gmp_trace]
    type = NodeSetsFromSideSetsGenerator
    input = gmp_side_2
  []
  [gmp_shared]
    type = ParsedGenerateNodeset
    input = gmp_trace
    new_nodeset_name = gmp_shared
    included_nodesets = Upper
    expression = 'if(x<(0.375),if(y<(0.25),if(x<(0.125),1,0),if(y<(0.75),0,if(x<(0.125),1,0))),if(y<(0.25),if(x<(0.625),0,if(x<(0.875),0,1)),if(x<(0.625),0,if(y<(0.75),0,if(x<(0.875),0,1)))))'
    enable_jit = false
  []
  [gmp_tied]
    type = ParsedGenerateNodeset
    input = gmp_shared
    new_nodeset_name = gmp_tied
    included_nodesets = Upper
    excluded_nodesets = gmp_shared
    expression = '1'
    enable_jit = false
  []
[]
