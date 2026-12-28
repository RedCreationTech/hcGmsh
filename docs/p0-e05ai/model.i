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
  [gmp_id_39]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_39
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_38]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_38
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_36]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_36
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_37]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_37
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_0]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_0
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_67]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_67
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_66]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_66
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_3]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_3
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
  [gmp_id_10]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_10
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_55]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_55
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_54]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_54
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_20]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_20
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_77]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_77
    execute_on = INITIAL
    outputs = none
  []
  [gmp_id_21]
    type = NearestNodeNumber
    nearest_node_number_uo = gmp_tie_find_21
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

[UserObjects/gmp_tie_find_39]
  type = NearestNodeNumberUO
  point = '0 0.375 -0.015625'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_39]
  type = Terminator
  expression = 'gmp_id_39!=39'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 39'
[]
[UserObjects/gmp_tie_find_38]
  type = NearestNodeNumberUO
  point = '0.5 0.375 0.18437500000000001'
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
[UserObjects/gmp_tie_find_36]
  type = NearestNodeNumberUO
  point = '0 0 -0.015625'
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
[UserObjects/gmp_tie_find_37]
  type = NearestNodeNumberUO
  point = '0.5 0 0.18437500000000001'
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
[UserObjects/gmp_tie_find_0]
  type = NearestNodeNumberUO
  point = '0.005387931034482759 0 -0.013469827586206892'
  boundary = Upper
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
[Constraints/gmp_tie_x_0]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '39 38 36 37'
  secondary_node_ids = 0
  weights = '0 0 0.98922413793103448 0.01077586206896558'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_0]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '39 38 36 37'
  secondary_node_ids = 0
  weights = '0 0 0.98922413793103448 0.01077586206896558'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_0]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '39 38 36 37'
  secondary_node_ids = 0
  weights = '0 0 0.98922413793103448 0.01077586206896558'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_67]
  type = NearestNodeNumberUO
  point = '0 1 -0.015625'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_67]
  type = Terminator
  expression = 'gmp_id_67!=67'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 67'
[]
[UserObjects/gmp_tie_find_66]
  type = NearestNodeNumberUO
  point = '0.5 1 0.18437500000000001'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_66]
  type = Terminator
  expression = 'gmp_id_66!=66'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 66'
[]
[UserObjects/gmp_tie_find_3]
  type = NearestNodeNumberUO
  point = '0.005387931034482759 1 -0.013469827586206899'
  boundary = Upper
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
[Constraints/gmp_tie_x_3]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '39 38 67 66'
  secondary_node_ids = 3
  weights = '0 0 0.98922413793103448 0.010775862068965469'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_3]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '39 38 67 66'
  secondary_node_ids = 3
  weights = '0 0 0.98922413793103448 0.010775862068965469'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_3]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '39 38 67 66'
  secondary_node_ids = 3
  weights = '0 0 0.98922413793103448 0.010775862068965469'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_8]
  type = NearestNodeNumberUO
  point = '0.25538793103448276 0 0.086530172413793127'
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
  primary = '39 38 36 37'
  secondary_node_ids = 8
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_8]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '39 38 36 37'
  secondary_node_ids = 8
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_8]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '39 38 36 37'
  secondary_node_ids = 8
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_11]
  type = NearestNodeNumberUO
  point = '0.005387931034482759 0.5 -0.013469827586206899'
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
  primary = '39 38 67 66'
  secondary_node_ids = 11
  weights = '0.79137931034482767 0.0086206896551723755 0.19784482758620692 0.0021551724137930939'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_11]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '39 38 67 66'
  secondary_node_ids = 11
  weights = '0.79137931034482767 0.0086206896551723755 0.19784482758620692 0.0021551724137930939'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_11]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '39 38 67 66'
  secondary_node_ids = 11
  weights = '0.79137931034482767 0.0086206896551723755 0.19784482758620692 0.0021551724137930939'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_10]
  type = NearestNodeNumberUO
  point = '0.25538793103448276 1 0.086530172413793086'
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
  primary = '39 38 67 66'
  secondary_node_ids = 10
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_10]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '39 38 67 66'
  secondary_node_ids = 10
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_10]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '39 38 67 66'
  secondary_node_ids = 10
  weights = '0 0 0.48922413793103448 0.51077586206896552'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_55]
  type = NearestNodeNumberUO
  point = '1 0.375 -0.015625'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_55]
  type = Terminator
  expression = 'gmp_id_55!=55'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 55'
[]
[UserObjects/gmp_tie_find_54]
  type = NearestNodeNumberUO
  point = '1 0 -0.015625'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_54]
  type = Terminator
  expression = 'gmp_id_54!=54'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 54'
[]
[UserObjects/gmp_tie_find_20]
  type = NearestNodeNumberUO
  point = '0.99461206896551724 0 -0.01346982758620693'
  boundary = Upper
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
[Constraints/gmp_tie_x_20]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '38 55 37 54'
  secondary_node_ids = 20
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_20]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '38 55 37 54'
  secondary_node_ids = 20
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_20]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '38 55 37 54'
  secondary_node_ids = 20
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_77]
  type = NearestNodeNumberUO
  point = '1 1 -0.015625'
  boundary = Lower
  execute_on = INITIAL
[]
[UserObjects/gmp_tie_guard_77]
  type = Terminator
  expression = 'gmp_id_77!=77'
  execute_on = INITIAL
  execution_order_group = 2
  error_level = ERROR
  message = 'Tie node index mismatch: 77'
[]
[UserObjects/gmp_tie_find_21]
  type = NearestNodeNumberUO
  point = '0.99461206896551724 1 -0.013469827586206882'
  boundary = Upper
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
[Constraints/gmp_tie_x_21]
  type = LinearNodalConstraint
  variable = disp_x_f
  variable_secondary = disp_x
  primary = '38 55 66 77'
  secondary_node_ids = 21
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_21]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '38 55 66 77'
  secondary_node_ids = 21
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_21]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '38 55 66 77'
  secondary_node_ids = 21
  weights = '0 0 0.010775862068965525 0.98922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_24]
  type = NearestNodeNumberUO
  point = '0.74461206896551724 0 0.086530172413793086'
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
  primary = '38 55 37 54'
  secondary_node_ids = 24
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_24]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '38 55 37 54'
  secondary_node_ids = 24
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_24]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '38 55 37 54'
  secondary_node_ids = 24
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_25]
  type = NearestNodeNumberUO
  point = '0.99461206896551724 0.5 -0.013469827586206882'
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
  primary = '38 55 66 77'
  secondary_node_ids = 25
  weights = '0.0086206896551724206 0.79137931034482767 0.0021551724137931052 0.19784482758620692'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_25]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '38 55 66 77'
  secondary_node_ids = 25
  weights = '0.0086206896551724206 0.79137931034482767 0.0021551724137931052 0.19784482758620692'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_25]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '38 55 66 77'
  secondary_node_ids = 25
  weights = '0.0086206896551724206 0.79137931034482767 0.0021551724137931052 0.19784482758620692'
  formulation = kinematic
  penalty = 3e10
[]
[UserObjects/gmp_tie_find_26]
  type = NearestNodeNumberUO
  point = '0.74461206896551724 1 0.086530172413793127'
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
  primary = '38 55 66 77'
  secondary_node_ids = 26
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_y_26]
  type = LinearNodalConstraint
  variable = disp_y_f
  variable_secondary = disp_y
  primary = '38 55 66 77'
  secondary_node_ids = 26
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]
[Constraints/gmp_tie_z_26]
  type = LinearNodalConstraint
  variable = disp_z_f
  variable_secondary = disp_z
  primary = '38 55 66 77'
  secondary_node_ids = 26
  weights = '0 0 0.51077586206896552 0.48922413793103448'
  formulation = kinematic
  penalty = 3e10
[]

[Mesh]
  [file]
    type = FileMeshGenerator
    file = bar.msh
  []
  [gmp_adjust]
    type = ParsedNodeTransformGenerator
    enable_jit = false
    input = file
    x_function = '(x)+(if(z<(0.14218750000000002),if(z<(-0.5078125),0,if(x<(0.5),if(y<(0.4375),if(y<(0.1875),if(x<(0.125),if(z<(-0.0078125),0,0.005387931034482759),0.0053879310344827624),0),if(y<(0.75),0.005387931034482759,if(x<(0.125),if(z<(-0.0078125),0,0.005387931034482759),0.0053879310344827624))),if(y<(0.4375),if(y<(0.1875),if(x<(0.875),-0.0053879310344827624,if(z<(-0.0078125),0,-0.0053879310344827624)),0),if(y<(0.75),-0.0053879310344827624,if(x<(0.875),-0.0053879310344827624,if(z<(-0.0078125),0,-0.0053879310344827624)))))),0))'
    z_function = '(z)+(if(z<(0.14218750000000002),if(z<(-0.5078125),0,if(x<(0.5),if(y<(0.4375),if(y<(0.1875),if(x<(0.125),if(z<(-0.0078125),0,-0.013469827586206892),-0.013469827586206878),0),if(y<(0.75),-0.013469827586206899,if(x<(0.125),if(z<(-0.0078125),0,-0.013469827586206899),-0.01346982758620692))),if(y<(0.4375),if(y<(0.1875),if(x<(0.875),-0.01346982758620692,if(z<(-0.0078125),0,-0.01346982758620693)),0),if(y<(0.75),-0.013469827586206882,if(x<(0.875),-0.013469827586206878,if(z<(-0.0078125),0,-0.013469827586206882)))))),0))'
  []
  [gmp_geometry]
    type = ElementOrderConversionGenerator
    input = gmp_adjust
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
    coord = '0 0 -1;0.5 0 -1;1 0 -1;0 0.375 -1;0.5 0.375 -1;1 0.375 -1;0 1 -1;0.5 1 -1;1 1 -1'
    new_boundary = gmp_side_2
  []
  [gmp_trace]
    type = NodeSetsFromSideSetsGenerator
    input = gmp_side_2
  []
  [gmp_tied]
    type = ParsedGenerateNodeset
    input = gmp_trace
    new_nodeset_name = gmp_tied
    included_nodesets = Upper
    expression = 'if(y<(0.25),if(x<(0.37769396551724138),1,if(x<(0.62230603448275867),0,1)),if(x<(0.37769396551724138),1,if(y<(0.75),if(x<(0.74730603448275867),0,1),if(x<(0.62230603448275867),0,1))))'
    enable_jit = false
  []
  [gmp_untied]
    type = ParsedGenerateNodeset
    input = gmp_tied
    new_nodeset_name = gmp_untied
    included_nodesets = Upper
    excluded_nodesets = gmp_tied
    expression = '1'
    enable_jit = false
  []
[]
