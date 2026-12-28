# The first 0.5 mm closes the gap. The remaining stroke includes penalty penetration.
[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [slab]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 40
    ny = 20
    xmax = 0.10
    ymax = 0.05
    subdomain_ids = 1
  []
  [concrete]
    type = RenameBoundaryGenerator
    input = slab
    old_boundary = 'top bottom'
    new_boundary = 'concrete_top concrete_bottom'
  []
  [steel]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 24
    ny = 12
    xmin = 0.02
    xmax = 0.08
    ymin = 0.0505
    ymax = 0.0805
    subdomain_ids = 2
    boundary_id_offset = 10
  []
  [punch]
    type = RenameBoundaryGenerator
    input = steel
    old_boundary = 'top bottom left right'
    new_boundary = 'punch_top punch_bottom punch_left punch_right'
  []
  [assembly]
    type = CombinerGenerator
    inputs = 'concrete punch'
  []
  [anchor]
    type = ExtraNodesetGenerator
    input = assembly
    coord = '0 0 0'
    new_boundary = bottom_left
  []
[]

[Physics/SolidMechanics/QuasiStatic]
  [indentation]
    strain = SMALL
    add_variables = true
    generate_output = 'vonmises_stress'
  []
[]

[Materials]
  [concrete]
    type = ComputeIsotropicElasticityTensor
    block = 1
    youngs_modulus = 30e9
    poissons_ratio = 0.2
  []
  [steel]
    type = ComputeIsotropicElasticityTensor
    block = 2
    youngs_modulus = 210e9
    poissons_ratio = 0.3
  []
  [stress]
    type = ComputeLinearElasticStress
  []
[]

[Contact]
  [interface]
    primary = concrete_top
    secondary = punch_bottom
    model = frictionless
    formulation = penalty
    penalty = 1e11
    normalize_penalty = true
    tangential_tolerance = 1e-4
  []
[]

[BCs]
  [support]
    type = DirichletBC
    boundary = concrete_bottom
    variable = disp_y
    value = 0
  []
  [anchor]
    type = DirichletBC
    boundary = bottom_left
    variable = disp_x
    value = 0
  []
  [guide]
    type = DirichletBC
    boundary = punch_top
    variable = disp_x
    value = 0
  []
  [stroke]
    type = FunctionDirichletBC
    boundary = punch_top
    variable = disp_y
    function = '-0.001*t'
  []
[]

[Postprocessors]
  [punch_disp_y]
    type = SideAverageValue
    variable = disp_y
    boundary = punch_top
  []
  [concrete_top_y]
    type = SideAverageValue
    variable = disp_y
    boundary = concrete_top
  []
  [max_vm]
    type = ElementExtremeValue
    variable = vonmises_stress
    value_type = max
  []
  [contact_pressure_max]
    type = NodalExtremeValue
    variable = contact_pressure
    boundary = punch_bottom
    value_type = max
  []
[]

[Preconditioning]
  [smp]
    type = SMP
    full = true
  []
[]

[Executioner]
  type = Transient
  dt = 0.1
  end_time = 1
  solve_type = PJFNK
  line_search = none
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_abs_tol = 1e-6
[]

[Outputs]
  exodus = true
  csv = true
[]
