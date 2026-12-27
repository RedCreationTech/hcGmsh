[Mesh/file]
  type = FileMeshGenerator
  file = mesh.msh
[]

[Materials]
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
  type = Transient
  scheme = implicit-euler
  end_time = 1
  num_steps = 100
  dt = 0.25
[]
