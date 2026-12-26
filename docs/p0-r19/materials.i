[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = cell_728a0787_3
    poissons_ratio = 0.3
    youngs_modulus = 210000000000
  []
  [Copper]
    type = ComputeIsotropicElasticityTensor
    block = 'cell_4bc2b9fd_2 cell_728a0787_2'
    poissons_ratio = 0.34
    youngs_modulus = 110000000000
  []
[]
