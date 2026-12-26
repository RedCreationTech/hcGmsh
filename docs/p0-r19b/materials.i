[Materials]
  [Steel]
    type = ComputeIsotropicElasticityTensor
    block = cell_b58086f4_3
    poissons_ratio = 0.3
    youngs_modulus = 210000000000
  []
  [Copper]
    type = ComputeIsotropicElasticityTensor
    block = 'cell_21f7e920_2 cell_b58086f4_2'
    poissons_ratio = 0.34
    youngs_modulus = 110000000000
  []
[]
