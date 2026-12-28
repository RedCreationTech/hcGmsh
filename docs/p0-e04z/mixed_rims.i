[Mesh/file]
  type = FileMeshGenerator
  file = mixed_rims.msh
[]

[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = 'LEFT.BODY RIGHT.BODY'
    poissons_ratio = 0.3
    youngs_modulus = 2.1e+11
  []
[]

[DiracKernels]
  [TipPair_cf_1]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.00390625 0 1.5'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_2]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.00390625 2 1.5'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_3]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.00390625 1 1.5'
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
  dtmin = 1e-05
  dtmax = 1
  [TimeStepper]
    type = IterationAdaptiveDT
    dt = 0.25
  []
[]
