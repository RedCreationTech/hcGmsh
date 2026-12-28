# E12 Stage 2a: 10-Year Aged Concrete Shear Wall Dynamic Mainshock-Aftershock (CDP, PGA = 0.35 g)
[GlobalParams]
  displacements = 'disp_x disp_y'
  out_of_plane_strain = strain_zz
[]

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 8
    ny = 16
    xmin = 0.0
    xmax = 3.0
    ymin = 0.0
    ymax = 6.0
  []
[]

[Variables]
  [disp_x]
  []
  [disp_y]
  []
  [strain_zz]
  []
[]

[AuxVariables]
  [vel_x]
  []
  [accel_x]
  []
  [vel_y]
  []
  [accel_y]
  []
  [DAMAGEC]
    order = CONSTANT
    family = MONOMIAL
  []
  [DAMAGET]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[Physics/SolidMechanics/Dynamic]
  [wall]
    add_variables = false
    velocities = 'vel_x vel_y'
    accelerations = 'accel_x accel_y'
    newmark_beta = 0.25
    newmark_gamma = 0.5
    hht_alpha = 0.0
    mass_damping_coefficient = 1.2
    stiffness_damping_coefficient = 0.002
    strain = SMALL
    incremental = true
    planar_formulation = WEAK_PLANE_STRESS
    density = density
    generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
  []
[]

[AuxKernels]
  [damagec_aux]
    type = MaterialRealAux
    property = compression_damage
    variable = DAMAGEC
  []
  [damaget_aux]
    type = MaterialRealAux
    property = tensile_damage
    variable = DAMAGET
  []
[]

[Functions]
  [base_accel]
    type = PiecewiseLinear
    data_file = mainshock_aftershock_accel.csv
    format = columns
    scale_factor = 0.35
  []
[]

[Kernels]
  [gravity_y]
    type = Gravity
    variable = disp_y
    value = -9.81
  []
[]

[BCs]
  [fix_base_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0.0
  []
  [base_accel_x]
    type = PresetAcceleration
    variable = disp_x
    boundary = bottom
    function = base_accel
    beta = 0.25
    velocity = vel_x
    acceleration = accel_x
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 28.5e9
    poissons_ratio = 0.2
  []
  [damage_plasticity_model]
    type = DamagePlasticityStressUpdate
    biaxial_uniaxial_compressive_stress_factor = 0.121
    dilatancy_factor = 0.59
    stiff_recovery_factor = 0.667
    yield_strength_in_tension = 2.60e6
    ft_ep_slope_factor_at_zero_ep = 0.5
    tensile_damage_at_half_tensile_strength = 0.5
    fracture_energy_in_tension = 150.0
    yield_strength_in_compression = 12.0e6
    maximum_strength_in_compression = 30.0e6
    compressive_damage_at_max_compressive_strength = 0.314
    fracture_energy_in_compression = 5000.0
    yield_function_tol = 2e-4
    smoothing_tol = 2.5e-2
  []
  [stress]
    type = ComputeMultipleInelasticDamageStress
    inelastic_models = 'damage_plasticity_model'
    perform_finite_strain_rotations = false
  []
  [density]
    type = GenericConstantMaterial
    prop_names = density
    prop_values = 2400.0
  []
[]

[Postprocessors]
  [crest_disp_x]
    type = SideAverageValue
    variable = disp_x
    boundary = top
  []
  [drift_pct]
    type = ParsedPostprocessor
    pp_names = 'crest_disp_x'
    expression = 'abs(crest_disp_x) / 6.0 * 100.0'
  []
  [max_drift_pct]
    type = TimeExtremeValue
    postprocessor = drift_pct
    value_type = max
  []
  [max_damaget]
    type = ElementExtremeValue
    variable = DAMAGET
    value_type = max
  []
  [avg_damaget]
    type = ElementAverageValue
    variable = DAMAGET
  []
  [max_vonmises]
    type = ElementExtremeValue
    variable = vonmises_stress
    value_type = max
  []
[]

[Preconditioning/smp]
  type = SMP
  full = true
[]

[Executioner]
  type = Transient
  start_time = 0.0
  end_time = 6.0
  dt = 0.025
  dtmin = 1e-4
  dtmax = 0.025
  line_search = 'bt'
  solve_type = PJFNK
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-6
  nl_abs_tol = 1e-4
  nl_max_its = 60
  [TimeStepper]
    type = IterationAdaptiveDT
    dt = 0.025
    optimal_iterations = 8
    iteration_window = 2
    linear_iteration_ratio = 1e6
    growth_factor = 1.25
    cutback_factor = 0.5
  []
[]

[Outputs]
  exodus = true
  csv = true
[]
