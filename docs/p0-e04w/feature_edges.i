[Mesh/file]
  type = FileMeshGenerator
  file = feature_edges.msh
[]

[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = BODY
    poissons_ratio = 0.3
    youngs_modulus = 2.1e+11
  []
[]

[BCs]
  [BC-1-U1]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_x
  []
  [BC-1-U2]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_y
  []
  [BC-1-U3]
    type = DirichletBC
    boundary = BASE
    value = 0
    variable = disp_z
  []
[]

[DiracKernels]
  [TipPair_cf_1]
    type = ConstantPointSource
    block = BODY
    point = '0 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_2]
    type = ConstantPointSource
    block = BODY
    point = '1 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_3]
    type = ConstantPointSource
    block = BODY
    point = '2 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_4]
    type = ConstantPointSource
    block = BODY
    point = '0.5 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_5]
    type = ConstantPointSource
    block = BODY
    point = '1.5 0 2'
    point_not_found_behavior = ERROR
    value = -8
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
