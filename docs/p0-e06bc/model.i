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
    boundary = ysym
    value = 0
    variable = disp_y
  []
  [sym_z]
    type = DirichletBC
    boundary = zsym
    value = 0
    variable = disp_z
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
  type = Steady
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-6
  petsc_options_iname = -pc_type
  petsc_options_value = lu
[]

[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = true
  block = concrete
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  automatic_eigenstrain_names = true
[]

[AuxVariables]
  [T]
    order = FIRST
    family = LAGRANGE
    initial_condition = 313.15
  []
[]

[Postprocessors]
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
