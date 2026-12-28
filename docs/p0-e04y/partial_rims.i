[Mesh/file]
  type = FileMeshGenerator
  file = partial_rims.msh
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
    point = '2 0.5 2.445068359375'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_2]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '2 1.25 2.445068359375'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_3]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '2 0.875 2.5'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_4]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '2 1.75 2.200927734375'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_5]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '2 1.5 2.347412109375'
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
