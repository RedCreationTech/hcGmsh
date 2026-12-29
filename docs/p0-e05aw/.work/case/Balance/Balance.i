[Mesh/file]
  type = FileMeshGenerator
  file = ../../../bar.msh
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
    x = '0 1 4 5 6 7 8 9'
    y = '0 -0.004 -0.004 -0.004 -0.0036 -0.0036 -0.0036 0'
  []
  [Slide]
    type = PiecewiseLinear
    x = '0 1 2 3 4 5 6 7 8 9'
    y = '0 0 0.00015 0.00045 0.004 0.0038 0.003 -0.0008 -0.003 -0.001'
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
  petsc_options_iname = '-pc_type -pc_factor_mat_solver_type'
  petsc_options_value = 'lu mumps'
  dt = 1
[]

[Preconditioning/smp]
  type = SMP
  full = true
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

[Mesh/gmp_mortar_1_union]
  type = ParsedGenerateSideset
  input = file
  combinatorial_geometry = '1'
  included_boundaries = 'BaseA BaseB Bridge'
  new_sideset_name = gmp_mortar_1_union
  replace = false
[]
[Mesh/gmp_mortar_1_main]
  type = LowerDBlockFromSidesetGenerator
  input = gmp_mortar_1_union
  sidesets = gmp_mortar_1_union
  new_block_name = gmp_mortar_1_main
[]
[Mesh/gmp_mortar_1_secondary]
  type = LowerDBlockFromSidesetGenerator
  input = gmp_mortar_1_main
  sidesets = SecondaryA
  new_block_name = gmp_mortar_1_secondary
[]
[Functions/gmp_mortar_1_mu]
  type = ParsedFunction
  expression = '0.10000000000000001+(0.079999999999999988)*min(1,max(0,(x-0)/1000))+(0.12)*min(1,max(0,(x-1000)/1000))'
[]
[Variables/gmp_mortar_1_n]
  block = gmp_mortar_1_secondary
  use_dual = true
[]
[Variables/gmp_mortar_1_t1]
  block = gmp_mortar_1_secondary
  use_dual = true
[]
[Variables/gmp_mortar_1_t2]
  block = gmp_mortar_1_secondary
  use_dual = true
[]
[UserObjects/gmp_mortar_1_vel]
  type = LMWeightedVelocitiesUserObject
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  lm_variable_normal = gmp_mortar_1_n
  lm_variable_tangential_one = gmp_mortar_1_t1
  lm_variable_tangential_two = gmp_mortar_1_t2
  secondary_variable = disp_x
  disp_x = disp_x
  disp_y = disp_y
  disp_z = disp_z
[]
[Constraints/gmp_mortar_1_law]
  type = ComputeFrictionalForceLMMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_n
  disp_x = disp_x
  disp_y = disp_y
  disp_z = disp_z
  use_displaced_mesh = true
  function_friction = gmp_mortar_1_mu
  c = 1e6
  c_t = 1e6
  friction_lm = gmp_mortar_1_t1
  friction_lm_dir = gmp_mortar_1_t2
  weighted_gap_uo = gmp_mortar_1_vel
  weighted_velocities_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_nx]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_n
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_ny]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_n
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_nz]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_n
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_t1x]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t1
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_t1y]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t1
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_t1z]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t1
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
[]
[Constraints/gmp_mortar_1_t2x]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t2
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
  direction = direction_2
[]
[Constraints/gmp_mortar_1_t2y]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t2
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
  direction = direction_2
[]
[Constraints/gmp_mortar_1_t2z]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryA
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_1_secondary
  variable = gmp_mortar_1_t2
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_1_vel
  direction = direction_2
[]
[Mesh/gmp_mortar_2_secondary]
  type = LowerDBlockFromSidesetGenerator
  input = gmp_mortar_1_secondary
  sidesets = SecondaryB
  new_block_name = gmp_mortar_2_secondary
[]
[Functions/gmp_mortar_2_mu]
  type = ParsedFunction
  expression = '0.10000000000000001+(0.079999999999999988)*min(1,max(0,(x-0)/1000))+(0.12)*min(1,max(0,(x-1000)/1000))'
[]
[Variables/gmp_mortar_2_n]
  block = gmp_mortar_2_secondary
  use_dual = true
[]
[Variables/gmp_mortar_2_t1]
  block = gmp_mortar_2_secondary
  use_dual = true
[]
[Variables/gmp_mortar_2_t2]
  block = gmp_mortar_2_secondary
  use_dual = true
[]
[UserObjects/gmp_mortar_2_vel]
  type = LMWeightedVelocitiesUserObject
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  lm_variable_normal = gmp_mortar_2_n
  lm_variable_tangential_one = gmp_mortar_2_t1
  lm_variable_tangential_two = gmp_mortar_2_t2
  secondary_variable = disp_x
  disp_x = disp_x
  disp_y = disp_y
  disp_z = disp_z
[]
[Constraints/gmp_mortar_2_law]
  type = ComputeFrictionalForceLMMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_n
  disp_x = disp_x
  disp_y = disp_y
  disp_z = disp_z
  use_displaced_mesh = true
  function_friction = gmp_mortar_2_mu
  c = 1e6
  c_t = 1e6
  friction_lm = gmp_mortar_2_t1
  friction_lm_dir = gmp_mortar_2_t2
  weighted_gap_uo = gmp_mortar_2_vel
  weighted_velocities_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_nx]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_n
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_ny]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_n
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_nz]
  type = NormalMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_n
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_gap_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_t1x]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t1
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_t1y]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t1
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_t1z]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t1
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
[]
[Constraints/gmp_mortar_2_t2x]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t2
  secondary_variable = disp_x
  component = x
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
  direction = direction_2
[]
[Constraints/gmp_mortar_2_t2y]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t2
  secondary_variable = disp_y
  component = y
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
  direction = direction_2
[]
[Constraints/gmp_mortar_2_t2z]
  type = TangentialMortarMechanicalContact
  primary_boundary = gmp_mortar_1_union
  secondary_boundary = SecondaryB
  primary_subdomain = gmp_mortar_1_main
  secondary_subdomain = gmp_mortar_2_secondary
  variable = gmp_mortar_2_t2
  secondary_variable = disp_z
  component = z
  use_displaced_mesh = true
  compute_lm_residuals = false
  weighted_velocities_uo = gmp_mortar_2_vel
  direction = direction_2
[]
