[Mesh/file]
  type = FileMeshGenerator
  file = mesh.msh
[]

[Materials]
  [stress]
    type = ComputeLinearElasticStress
  []
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = 'LEFT.BODY RIGHT.BODY'
    poissons_ratio = 0.3
    youngs_modulus = 2.1e+11
  []
[]

[BCs]
  [BC-1-U1]
    type = DirichletBC
    boundary = JOINT
    value = 0
    variable = disp_x
  []
  [BC-1-U2]
    type = DirichletBC
    boundary = JOINT
    value = 0
    variable = disp_y
  []
  [BC-1-U3]
    type = DirichletBC
    boundary = JOINT
    value = 0
    variable = disp_z
  []
  [BC-2-U1]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_x
  []
  [BC-2-U2]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_y
  []
  [BC-2-U3]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_z
  []
[]

[DiracKernels]
  [Force-1]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '2.2204460492503131e-16 2 1'
    point_not_found_behavior = ERROR
    value = 10000
    variable = disp_z
  []
[]

[Executioner]
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  petsc_options_iname = -pc_type
  petsc_options_value = lu
  type = Transient
  scheme = implicit-euler
  end_time = 1
  num_steps = 100
  dt = 0.25
[]

[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = true
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  save_in = 'resid_x resid_y resid_z'
[]

[AuxVariables]
  [resid_x]
  []
  [resid_y]
  []
  [resid_z]
  []
[]

[Postprocessors]
  [left_reaction]
    type = NodalSum
    variable = resid_z
    boundary = BASE
  []
  [right_reaction]
    type = NodalSum
    variable = resid_z
    boundary = JOINT
  []
  [tip_z]
    type = NodalSum
    variable = disp_z
    boundary = TOP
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
