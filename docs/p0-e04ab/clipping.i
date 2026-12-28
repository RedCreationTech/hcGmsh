[Mesh/file]
  type = FileMeshGenerator
  file = clipping.msh
[]

[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = 'LEFT.BODY RIGHT.BODY LAYER3.BODY LAYER4.BODY LAYER5.BODY LAYER6.BODY LAYER7.BODY LAYER8.BODY LAYER9.BODY LAYER10.BODY LAYER11.BODY LAYER12.BODY'
    poissons_ratio = 0.3
    youngs_modulus = 2.1e+11
  []
[]

[DiracKernels]
  [TipPair_cf_1]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.0625 -2 -2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_2]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.0625 2 -2'
    point_not_found_behavior = ERROR
    value = -8
    variable = disp_z
  []
  [TipPair_cf_3]
    type = ConstantPointSource
    block = RIGHT.BODY
    point = '1.0625 0 -2'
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
