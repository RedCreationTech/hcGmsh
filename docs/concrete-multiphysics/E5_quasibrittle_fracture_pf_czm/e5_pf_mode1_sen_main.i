# E5 PF-CZM Staggered MultiApp Main (e5_pf_mode1_sen, mode=mode1, l=8.0mm, h=2.50mm < l/2)
[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 40
    ny = 40
    xmin = 0.0
    xmax = 0.10
    ymin = 0.0
    ymax = 0.10
  []
  [notch_box]
    type = SubdomainBoundingBoxGenerator
    input = gen
    bottom_left = '-0.001 0.0475 -0.01'
    top_right = '0.050 0.0525 0.01'
    block_id = 99
  []
  [del_notch]
    type = BlockDeletionGenerator
    input = notch_box
    block = 99
  []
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
  [react_x]
  []
  [react_y]
  []
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  add_variables = true
  planar_formulation = PLANE_STRAIN
  generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
  save_in = 'react_x react_y'
[]

[AuxKernels]
  [psi_plus_aux]
    type = MaterialRealAux
    variable = psi_plus
    property = psi_plus_prop
    execute_on = 'timestep_end'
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
    function = '5.5e-5 * t'
  []
[]

[Materials]
  [pfbulk_props]
    type = GenericConstantMaterial
    prop_names = 'gc_prop l'
    prop_values = '100.0 0.008'
  []
  [elasticity_tensor]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 3.000000e+10
    poissons_ratio = 0.2
  []
  [degradation]
    type = DerivativeParsedMaterial
    property_name = degradation
    coupled_variables = 'd'
    constant_names = 'a1 a2 k0'
    constant_expressions = '46.627425 -0.5000 1e-6'
    expression = '(1 - d)^2 / ((1 - d)^2 + a1 * d * (1 + a2 * d)) * (1 - k0) + k0'
    derivative_order = 2
  []
  [local_fracture_energy]
    type = DerivativeParsedMaterial
    property_name = local_fracture_energy
    coupled_variables = 'd'
    constant_names = 'Gc ell pi'
    constant_expressions = '100.0 0.008 3.141592653589793'
    expression = 'Gc / (pi * ell) * (2 * d - d^2)'
    derivative_order = 2
  []
  [damage_stress]
    type = ComputeLinearElasticPFFractureStress
    c = d
    E_name = elastic_energy
    D_name = degradation
    F_name = local_fracture_energy
    decomposition_type = strain_spectral
    use_snes_vi_solver = true
  []
  [psi_plus_mat]
    type = ParsedMaterial
    property_name = psi_plus_prop
    material_property_names = 'elastic_energy degradation'
    expression = 'max(0.0, elastic_energy / max(degradation, 1e-6))'
  []
[]

[MultiApps]
  [fracture]
    type = TransientMultiApp
    input_files = e5_pf_mode1_sen_sub.i
    execute_on = 'timestep_end'
    sub_cycling = false
  []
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
  [load_disp]
    type = SideAverageValue
    variable = disp_y
    boundary = top
  []
  [react_force]
    type = NodalSum
    variable = react_y
    boundary = top
  []
  [max_d]
    type = NodalExtremeValue
    variable = d
    value_type = max
  []
  [crack_area_proxy]
    type = ElementIntegralVariablePostprocessor
    variable = d
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  solve_type = 'NEWTON'
  line_search = none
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
