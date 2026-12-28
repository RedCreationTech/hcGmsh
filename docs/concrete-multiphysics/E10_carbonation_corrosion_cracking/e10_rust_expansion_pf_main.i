# E10.2 Non-Uniform Rebar Rust-Expansion Cover Cracking (PF-CZM MainApp)
# Rebar hole center (0.05, 0.032), R = 0.008 m, cover c = 24 mm to bottom free face y=0
# Length scale l = 4.0 mm, cover mesh h_in = 1.6 mm < l/2

[Mesh]
  [file]
    type = FileMeshGenerator
    file = cover_rebar_section.msh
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

[Functions]
  [rust_ux]
    type = ParsedFunction
    expression = '7.5e-5 * t * (0.25 + 0.75 * max(0.0, -(y - 0.032) / max(1e-9, sqrt((x - 0.05)^2 + (y - 0.032)^2)))^2) * ((x - 0.05) / max(1e-9, sqrt((x - 0.05)^2 + (y - 0.032)^2)))'
  []
  [rust_uy]
    type = ParsedFunction
    expression = '7.5e-5 * t * (0.25 + 0.75 * max(0.0, -(y - 0.032) / max(1e-9, sqrt((x - 0.05)^2 + (y - 0.032)^2)))^2) * ((y - 0.032) / max(1e-9, sqrt((x - 0.05)^2 + (y - 0.032)^2)))'
  []
[]

[BCs]
  [top_y]
    type = DirichletBC
    variable = disp_y
    boundary = top
    value = 0.0
  []
  [top_x]
    type = DirichletBC
    variable = disp_x
    boundary = top
    value = 0.0
  []
  [rebar_ux]
    type = FunctionDirichletBC
    variable = disp_x
    boundary = rebar_hole
    function = rust_ux
  []
  [rebar_uy]
    type = FunctionDirichletBC
    variable = disp_y
    boundary = rebar_hole
    function = rust_uy
  []
[]

[Materials]
  [pfbulk_props]
    type = GenericConstantMaterial
    prop_names = 'gc_prop l'
    prop_values = '100.0 0.004'
  []
  [elasticity_tensor]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 3.0e10
    poissons_ratio = 0.2
  []
  [degradation]
    type = DerivativeParsedMaterial
    property_name = degradation
    coupled_variables = 'd'
    constant_names = 'a1 a2 k0'
    constant_expressions = '93.25485 -0.5000 1e-6'
    expression = '(1 - d)^2 / ((1 - d)^2 + a1 * d * (1 + a2 * d)) * (1 - k0) + k0'
    derivative_order = 2
  []
  [local_fracture_energy]
    type = DerivativeParsedMaterial
    property_name = local_fracture_energy
    coupled_variables = 'd'
    constant_names = 'Gc ell pi'
    constant_expressions = '100.0 0.004 3.141592653589793'
    expression = 'Gc / (pi * ell) * (2 * d - d^2)'
    derivative_order = 2
  []
  [damage_stress]
    type = ComputeLinearElasticPFFractureStress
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
    expression = 'max(0.0, elastic_energy / max(degradation, 1e-6))'
  []
[]

[MultiApps]
  [fracture]
    type = TransientMultiApp
    input_files = e10_rust_expansion_pf_sub.i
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
  [max_d]
    type = NodalExtremeValue
    variable = d
    value_type = max
  []
  [max_d_bottom]
    type = SideExtremeValue
    variable = d
    boundary = bottom
    value_type = max
  []
  [avg_d]
    type = ElementAverageValue
    variable = d
  []
  [react_force_y]
    type = NodalSum
    variable = react_y
    boundary = top
  []
  [crack_length_est]
    type = ParsedPostprocessor
    pp_names = 'crack_area_proxy'
    expression = 'crack_area_proxy / 0.004'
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
  solve_type = 'PJFNK'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_max_its = 60
  nl_rel_tol = 1e-6
  nl_abs_tol = 1e-4
  fixed_point_max_its = 3
  accept_on_max_fixed_point_iteration = true
  fixed_point_rel_tol = 1e-4
  fixed_point_abs_tol = 1e-5
  dt = 0.04
  dtmin = 0.004
  end_time = 1.0
[]

[Outputs]
  exodus = true
  csv = true
[]
