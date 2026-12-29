[Mesh/file]
  type = FileMeshGenerator
  file = bar.msh
[]

[BCs]
  [FixedA_disp_x]
    type = DirichletBC
    boundary = FixedA
    value = 0
    variable = disp_x
  []
  [FixedB_disp_x]
    type = DirichletBC
    boundary = FixedB
    value = 0
    variable = disp_x
  []
  [Roof_disp_x]
    type = FunctionDirichletBC
    boundary = Roof
    function = Slide
    variable = disp_x
  []
  [FixedA_disp_y]
    type = DirichletBC
    boundary = FixedA
    value = 0
    variable = disp_y
  []
  [FixedB_disp_y]
    type = DirichletBC
    boundary = FixedB
    value = 0
    variable = disp_y
  []
  [Roof_disp_y]
    type = DirichletBC
    boundary = Roof
    value = 0
    variable = disp_y
  []
  [FixedA_disp_z]
    type = DirichletBC
    boundary = FixedA
    value = 0
    variable = disp_z
  []
  [FixedB_disp_z]
    type = DirichletBC
    boundary = FixedB
    value = 0
    variable = disp_z
  []
  [Roof_disp_z]
    type = FunctionDirichletBC
    boundary = Roof
    function = Travel
    variable = disp_z
  []
[]

[Functions]
  [Travel]
    type = PiecewiseLinear
    x = '0 1 8 9'
    y = '0 -0.004 -0.004 0'
  []
  [Slide]
    type = PiecewiseLinear
    x = '0 1 2 3 4 5 6 7 8 9'
    y = '0 0 0.00015 0.0006 0.003 0.0028 0.002 -0.0008 -0.0023 -0.0023'
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    block = concrete
    poissons_ratio = 0
    youngs_modulus = 1000000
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
  end_time = 9
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  num_steps = 10
  petsc_options_iname = -pc_type
  petsc_options_value = lu
  dt = 1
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

[Contact]
  [PairA]
    primary = MainA
    secondary = SecondaryA
    model = coulomb
    formulation = penalty
    friction_coefficient = 0.2
    tangential_tolerance = 0.01
    penalty = 1e+08
    normalize_penalty = true
  []
  [PairB]
    primary = MainB
    secondary = SecondaryB
    model = coulomb
    formulation = penalty
    friction_coefficient = 0.2
    tangential_tolerance = 0.01
    penalty = 1e+08
    normalize_penalty = false
  []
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
  [FixedA_reaction_x]
    type = NodalSum
    variable = resid_x
    boundary = FixedA
  []
  [FixedA_reaction_y]
    type = NodalSum
    variable = resid_y
    boundary = FixedA
  []
  [FixedA_reaction_z]
    type = NodalSum
    variable = resid_z
    boundary = FixedA
  []
  [FixedB_reaction_x]
    type = NodalSum
    variable = resid_x
    boundary = FixedB
  []
  [FixedB_reaction_y]
    type = NodalSum
    variable = resid_y
    boundary = FixedB
  []
  [FixedB_reaction_z]
    type = NodalSum
    variable = resid_z
    boundary = FixedB
  []
[]
