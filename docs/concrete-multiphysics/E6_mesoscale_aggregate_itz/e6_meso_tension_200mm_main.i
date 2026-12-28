# E6 Meso-Scale 3-Phase Concrete Tension (D=200mm, fixed PF-CZM length l=18mm)
[Mesh]
  type = FileMesh
  file = meso_tension_200mm.msh
[]

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[AuxVariables]
  [d]
    order = FIRST
    family = LAGRANGE
    initial_condition = 0.0
  []
  [psi_plus]
    order = CONSTANT
    family = MONOMIAL
  []
  [phase_id]
    order = CONSTANT
    family = MONOMIAL
  []
  [react_y]
  []
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  add_variables = true
  planar_formulation = PLANE_STRAIN
  generate_output = 'stress_yy vonmises_stress'
  save_in = 'react_x react_y'
[]

[AuxVariables/react_x]
[]

[AuxKernels]
  [psi_plus_aux]
    type = MaterialRealAux
    variable = psi_plus
    property = psi_plus_prop
    execute_on = 'timestep_end'
  []
  [phase_agg]
    type = ConstantAux
    block = 1
    variable = phase_id
    value = 1
    execute_on = initial
  []
  [phase_mortar]
    type = ConstantAux
    block = 2
    variable = phase_id
    value = 2
    execute_on = initial
  []
  [phase_itz]
    type = ConstantAux
    block = 3
    variable = phase_id
    value = 3
    execute_on = initial
  []
[]

[BCs]
  [bot_x]
    type = DirichletBC
    variable = disp_x
    boundary = bottom
    value = 0
  []
  [bot_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0
  []
  [top_x]
    type = DirichletBC
    variable = disp_x
    boundary = top
    value = 0
  []
  [top_y]
    type = FunctionDirichletBC
    variable = disp_y
    boundary = top
    function = '9.500000e-05 * t'
  []
[]

[Materials]
  [pfbulk_agg]
    type = GenericConstantMaterial
    block = 1
    prop_names = 'gc_prop l'
    prop_values = '450.0 0.018'
  []
  [pfbulk_mortar]
    type = GenericConstantMaterial
    block = 2
    prop_names = 'gc_prop l'
    prop_values = '95.0 0.018'
  []
  [pfbulk_itz]
    type = GenericConstantMaterial
    block = 3
    prop_names = 'gc_prop l'
    prop_values = '35.0 0.018'
  []
  [elas_agg]
    type = ComputeIsotropicElasticityTensor
    block = 1
    youngs_modulus = 6.000000e+10
    poissons_ratio = 0.18
  []
  [deg_agg]
    type = DerivativeParsedMaterial
    block = 1
    property_name = degradation
    coupled_variables = 'd'
    constant_names = 'a1 a2 k0'
    constant_expressions = '13.262912 -0.5000 1e-5'
    expression = '(1 - d)^2 / ((1 - d)^2 + a1 * d * (1 + a2 * d)) * (1 - k0) + k0'
    derivative_order = 2
  []
  [lfe_agg]
    type = DerivativeParsedMaterial
    block = 1
    property_name = local_fracture_energy
    coupled_variables = 'd'
    constant_names = 'Gc ell pi'
    constant_expressions = '450.0 0.018 3.141592653589793'
    expression = 'Gc / (pi * ell) * (2 * d - d^2)'
    derivative_order = 2
  []
  [stress_agg]
    type = ComputeLinearElasticPFFractureStress
    block = 1
    c = d
    E_name = elastic_energy
    D_name = degradation
    F_name = local_fracture_energy
    decomposition_type = strain_vol_dev
    use_snes_vi_solver = true
  []
  [elas_mortar]
    type = ComputeIsotropicElasticityTensor
    block = 2
    youngs_modulus = 2.500000e+10
    poissons_ratio = 0.2
  []
  [deg_mortar]
    type = DerivativeParsedMaterial
    block = 2
    property_name = degradation
    coupled_variables = 'd'
    constant_names = 'a1 a2 k0'
    constant_expressions = '13.714031 -0.5000 1e-5'
    expression = '(1 - d)^2 / ((1 - d)^2 + a1 * d * (1 + a2 * d)) * (1 - k0) + k0'
    derivative_order = 2
  []
  [lfe_mortar]
    type = DerivativeParsedMaterial
    block = 2
    property_name = local_fracture_energy
    coupled_variables = 'd'
    constant_names = 'Gc ell pi'
    constant_expressions = '95.0 0.018 3.141592653589793'
    expression = 'Gc / (pi * ell) * (2 * d - d^2)'
    derivative_order = 2
  []
  [stress_mortar]
    type = ComputeLinearElasticPFFractureStress
    block = 2
    c = d
    E_name = elastic_energy
    D_name = degradation
    F_name = local_fracture_energy
    decomposition_type = strain_vol_dev
    use_snes_vi_solver = true
  []
  [elas_itz]
    type = ComputeIsotropicElasticityTensor
    block = 3
    youngs_modulus = 1.800000e+10
    poissons_ratio = 0.22
  []
  [deg_itz]
    type = DerivativeParsedMaterial
    block = 3
    property_name = degradation
    coupled_variables = 'd'
    constant_names = 'a1 a2 k0'
    constant_expressions = '13.754131 -0.5000 1e-5'
    expression = '(1 - d)^2 / ((1 - d)^2 + a1 * d * (1 + a2 * d)) * (1 - k0) + k0'
    derivative_order = 2
  []
  [lfe_itz]
    type = DerivativeParsedMaterial
    block = 3
    property_name = local_fracture_energy
    coupled_variables = 'd'
    constant_names = 'Gc ell pi'
    constant_expressions = '35.0 0.018 3.141592653589793'
    expression = 'Gc / (pi * ell) * (2 * d - d^2)'
    derivative_order = 2
  []
  [stress_itz]
    type = ComputeLinearElasticPFFractureStress
    block = 3
    c = d
    E_name = elastic_energy
    D_name = degradation
    F_name = local_fracture_energy
    decomposition_type = strain_vol_dev
    use_snes_vi_solver = true
  []
  [psi_plus_mat]
    type = ParsedMaterial
    property_name = psi_plus_prop
    material_property_names = 'elastic_energy degradation'
    expression = 'max(0.0, elastic_energy / max(degradation, 1e-5))'
  []
[]

[MultiApps/fracture]
  type = TransientMultiApp
  input_files = e6_meso_tension_200mm_sub.i
  execute_on = 'timestep_end'
  sub_cycling = false
[]

[Transfers]
  [to_sub]
    type = MultiAppCopyTransfer
    to_multi_app = fracture
    source_variable = psi_plus
    variable = psi_plus
  []
  [from_sub]
    type = MultiAppCopyTransfer
    from_multi_app = fracture
    source_variable = d
    variable = d
  []
[]

[Postprocessors]
  [top_disp]
    type = SideAverageValue
    variable = disp_y
    boundary = top
  []
  [react_force]
    type = NodalSum
    variable = react_y
    boundary = top
  []
  [max_d_agg]
    type = ElementExtremeValue
    variable = d
    block = 1
    value_type = max
  []
  [avg_d_itz]
    type = ElementAverageValue
    variable = d
    block = 3
  []
  [avg_d_mortar]
    type = ElementAverageValue
    variable = d
    block = 2
  []
  [max_d]
    type = NodalExtremeValue
    variable = d
    value_type = max
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'PJFNK'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_max_its = 40
  nl_rel_tol = 1e-6
  nl_abs_tol = 1e-5
  fixed_point_max_its = 3
  accept_on_max_fixed_point_iteration = true
  fixed_point_rel_tol = 1e-4
  fixed_point_abs_tol = 1e-5
  dt = 0.05
  dtmin = 0.005
  end_time = 1.0
[]

[Outputs]
  exodus = true
  csv = true
[]
