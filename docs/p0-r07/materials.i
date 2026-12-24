[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = cell_a880a175_3
    poissons_ratio = 0.3
    youngs_modulus = 210000000000
  []
  [Copper]
    type = ComputeIsotropicElasticityTensor
    block = 'cell_16db2487_2 cell_a880a175_2'
    poissons_ratio = 0.34
    youngs_modulus = 110000000000
  []
[]
