[Mesh/file]
  type = FileMeshGenerator
  file = curved_fan.msh
[]

[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = 'LEFT.BODY RIGHT.BODY LEFT.WING RIGHT.WING'
    poissons_ratio = 0.3
    youngs_modulus = 2.1e+11
  []
[]

[DiracKernels]
  [TipPair_cf_1]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '0.5 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_2]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '2 0 2.25'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_3]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '1.5 0 2.125'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_4]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '3 0 2.5'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_5]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '2.5 0 2.375'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_6]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '0 0 2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_7]
    type = ConstantPointSource
    block = LEFT.BODY
    point = '1 0 2'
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
