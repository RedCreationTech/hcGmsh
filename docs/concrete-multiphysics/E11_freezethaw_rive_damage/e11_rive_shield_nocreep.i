# E11.2a Nuclear Biological Shield Wall Fast-Neutron RIVE Swelling (No Creep baseline)
# 1.0 m thick wall (x in [0, 1.0]) x 0.4 m tall, time unit = days (40 yr = 14600 days)
# Inner wall x=0 reaches 1.0e19 n/cm^2 fast-neutron fluence, attenuated exp(-x/0.14)

[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 50
    ny = 8
    xmin = 0.0
    xmax = 1.0
    ymin = 0.0
    ymax = 0.4
  []
[]

[Physics/SolidMechanics/QuasiStatic/all]
  strain = SMALL
  incremental = true
  add_variables = true
  planar_formulation = PLANE_STRAIN
  eigenstrain_names = rive_eigen
  generate_output = 'stress_xx stress_yy vonmises_stress'
[]

[AuxVariables]
  [fluence]
    order = FIRST
    family = LAGRANGE
  []
  [damage]
    order = CONSTANT
    family = MONOMIAL
  []
  [rive_vol_aux]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[AuxKernels]
  [fluence_aux]
    type = FunctionAux
    variable = fluence
    function = '(t / 14600.0) * exp(-x / 0.14)'
    execute_on = 'INITIAL TIMESTEP_BEGIN'
  []
  [dmg_aux]
    type = MaterialRealAux
    variable = damage
    property = damage_index
    execute_on = 'initial timestep_end'
  []
  [rive_aux]
    type = MaterialRealAux
    variable = rive_vol_aux
    property = rive_vol
    execute_on = 'initial timestep_end'
  []
[]

[BCs]
  [bot_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0.0
  []
  [top_y]
    type = DirichletBC
    variable = disp_y
    boundary = top
    value = 0.0
  []
  [outer_x]
    type = DirichletBC
    variable = disp_x
    boundary = right
    value = 0.0
  []
[]

[Materials]
  [elasticity]
    type = ComputeIsotropicElasticityTensor
    youngs_modulus = 35e9
    poissons_ratio = 0.2
  []
  [rive_mat]
    type = ParsedMaterial
    property_name = rive_vol
    coupled_variables = 'fluence'
    # Zubov-Ivanov sigmoidal fast-neutron RIVE swelling (~0.95% at Phi=1e19 n/cm^2)
    expression = '0.012 * (1.0 - exp(-fluence / 0.35)) / (1.0 + 2.5 * exp(-fluence / 0.35))'
  []
  [rive_eigen]
    type = ComputeVolumetricEigenstrain
    eigenstrain_name = rive_eigen
    volumetric_materials = rive_vol
    args = 'fluence'
  []
  [mazars]
    type = MazarsDamage
    tensile_strength = 3.2e6
    a_t = 0.88
    b_t = 10000.0
    a_c = 1.0
    b_c = 1200.0
  []
  [stress]
    type = ComputeDamageStress
    damage_model = mazars
  []
[]

[Postprocessors]
  [max_damage]
    type = ElementExtremeValue
    variable = damage
    value_type = max
  []
  [damage_inner_150mm]
    type = PointValue
    variable = damage
    point = '0.05 0.20 0'
  []
  [damage_outer_800mm]
    type = PointValue
    variable = damage
    point = '0.80 0.20 0'
  []
  [min_stress_yy_MPa]
    type = ParsedPostprocessor
    pp_names = 'min_syy'
    expression = 'min_syy / 1e6'
  []
  [min_syy]
    type = ElementExtremeValue
    variable = stress_yy
    value_type = min
  []
  [max_syy]
    type = ElementExtremeValue
    variable = stress_yy
    value_type = max
  []
  [max_stress_yy_MPa]
    type = ParsedPostprocessor
    pp_names = 'max_syy'
    expression = 'max_syy / 1e6'
  []
  [max_vonmises_MPa]
    type = ParsedPostprocessor
    pp_names = 'max_vm'
    expression = 'max_vm / 1e6'
  []
  [max_vm]
    type = ElementExtremeValue
    variable = vonmises_stress
    value_type = max
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'fluence damage stress_yy stress_xx rive_vol_aux'
    start_point = '0.0 0.20 0.0'
    end_point = '1.0 0.20 0.0'
    num_points = 51
    sort_by = x
    execute_on = 'FINAL'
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
  nl_rel_tol = 1e-6
  nl_abs_tol = 1e-4
  nl_max_its = 50
  dt = 365.0
  end_time = 14600.0
[]

[Outputs]
  exodus = true
  csv = true
  [profile_csv]
    type = CSV
    execute_on = 'FINAL'
    show = 'profile'
  []
[]
