[Mesh/file]
  type = FileMeshGenerator
  file = bar.msh
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    block = Body
    poissons_ratio = 0.2
    youngs_modulus = 30000000000
  []
  [thermal]
    type = ComputeThermalExpansionEigenstrain
    block = Body
    eigenstrain_name = thermal_expansion
    stress_free_temperature = 293.15
    temperature = T
    thermal_expansion_coeff = 1e-5
  []
  [stress]
    type = ComputeLinearElasticStress
    block = Body
  []
[]

[BCs]
  [left_x]
    type = DirichletBC
    boundary = MixedRoof
    value = 0
    variable = disp_x
  []
  [sym_y]
    type = DirichletBC
    boundary = MixedRoof
    value = 0
    variable = disp_y
  []
  [sym_z]
    type = DirichletBC
    boundary = MixedRoof
    value = 0
    variable = disp_z
  []
  [Pressure]
    [Press]
      boundary = CurvedBase
      factor = -78.948115139661
    []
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
  end_time = 1
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-6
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
  block = Body
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  save_in = 'resid_x resid_y resid_z'
  automatic_eigenstrain_names = true
[]

[AuxVariables]
  [resid_x]
    order = SECOND
  []
  [resid_y]
    order = SECOND
  []
  [resid_z]
    order = SECOND
  []
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 293.15
  []
[]

[Postprocessors]
  [MixedRoof_reaction_x]
    type = NodalSum
    variable = resid_x
    boundary = MixedRoof
  []
  [MixedRoof_reaction_y]
    type = NodalSum
    variable = resid_y
    boundary = MixedRoof
  []
  [MixedRoof_reaction_z]
    type = NodalSum
    variable = resid_z
    boundary = MixedRoof
  []
  [T_mean]
    type = ElementAverageValue
    execute_on = TIMESTEP_END
    variable = T
  []
  [ux_right]
    type = SideAverageValue
    boundary = CurvedBase
    execute_on = TIMESTEP_END
    variable = disp_x
  []
  [sxx_mean]
    type = ElementAverageValue
    execute_on = TIMESTEP_END
    variable = stress_xx
  []
[]
