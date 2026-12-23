[Materials]
  [Copper]
    type = ComputeIsotropicElasticityTensor
    block = cell_b5543501_1
    poissons_ratio = 0.34
    youngs_modulus = 110000000000
  []
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = cell_b5543501_2
    poissons_ratio = 0.3
    youngs_modulus = 210000000000
  []
[]
