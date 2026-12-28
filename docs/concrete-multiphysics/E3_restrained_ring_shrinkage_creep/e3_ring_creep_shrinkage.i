# E3 Restrained Concrete Ring (ASTM C1581 style): with_creep
# Inner Invar steel ring (block=1, r=0.15..0.165 m, E=145 GPa) restraining drying concrete ring (block=2, r=0.165..0.215 m, E=30 GPa)
[GlobalParams]
  displacements = 'disp_x disp_y'
[]

[Mesh]
  [steel_raw]
    type = AnnularMeshGenerator
    nr = 4
    nt = 24
    rmin = 0.150
    rmax = 0.165
    dmin = 0
    dmax = 90
    quad_subdomain_id = 1
    tri_subdomain_id = 10
  []
  [steel_ring]
    type = RenameBoundaryGenerator
    input = steel_raw
    old_boundary = 'rmin rmax dmin dmax'
    new_boundary = 'steel_inner steel_outer steel_symm_y steel_symm_x'
  []
  [concrete_raw]
    type = AnnularMeshGenerator
    nr = 10
    nt = 24
    rmin = 0.165
    rmax = 0.215
    dmin = 0
    dmax = 90
    quad_subdomain_id = 2
    tri_subdomain_id = 20
  []
  [concrete_ring]
    type = RenameBoundaryGenerator
    input = concrete_raw
    old_boundary = 'rmin rmax dmin dmax'
    new_boundary = 'conc_inner conc_outer conc_symm_y conc_symm_x'
  []
  [ring]
    type = StitchMeshGenerator
    inputs = 'steel_ring concrete_ring'
    stitch_boundaries_pairs = 'steel_outer conc_inner'
  []
[]

[AuxVariables]
  [rh]
    order = FIRST
    family = LAGRANGE
    initial_condition = 1.0
  []
  [hoop_stress]
    order = CONSTANT
    family = MONOMIAL
  []
  [hoop_strain]
    order = CONSTANT
    family = MONOMIAL
  []
[]

[Functions]
  [drying_rh]
    type = ParsedFunction
    expression = '1.0 - 0.5 * (1.0 - exp(-t / 7.0)) * (0.35 + 0.65 * max(0.0, (sqrt(x*x + y*y) - 0.165) / 0.050))'
  []
[]

[AuxKernels]
  [rh_aux]
    type = FunctionAux
    variable = rh
    function = drying_rh
    execute_on = 'initial timestep_begin'
  []
  [hoop_stress_aux]
    type = RankTwoScalarAux
    variable = hoop_stress
    rank_two_tensor = stress
    scalar_type = HoopStress
    point1 = '0 0 0'
    point2 = '0 0 1'
    execute_on = 'timestep_end'
  []
  [hoop_strain_aux]
    type = RankTwoScalarAux
    variable = hoop_strain
    rank_two_tensor = total_strain
    scalar_type = HoopStress
    point1 = '0 0 0'
    point2 = '0 0 1'
    execute_on = 'timestep_end'
  []
[]

[Physics/SolidMechanics/QuasiStatic]
  [steel]
    block = 1
    strain = SMALL
    add_variables = true
    planar_formulation = WEAK_PLANE_STRESS
    out_of_plane_strain = out_of_plane_strain
    generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
  []
  [concrete]
    block = 2
    strain = SMALL
    add_variables = true
    planar_formulation = WEAK_PLANE_STRESS
    out_of_plane_strain = out_of_plane_strain
    eigenstrain_names = 'shrinkage'
    generate_output = 'stress_xx stress_yy stress_xy vonmises_stress'
  []
[]

[Variables]
  [out_of_plane_strain]
  []
[]

[BCs]
  [symm_y_steel]
    type = DirichletBC
    variable = disp_y
    boundary = 'steel_symm_y conc_symm_y'
    value = 0
  []
  [symm_x_steel]
    type = DirichletBC
    variable = disp_x
    boundary = 'steel_symm_x conc_symm_x'
    value = 0
  []
[]

[Materials]
  [elastic_steel]
    type = ComputeIsotropicElasticityTensor
    block = 1
    youngs_modulus = 145e9
    poissons_ratio = 0.29
  []
  [stress_steel]
    type = ComputeLinearElasticStress
    block = 1
  []
  [stress_concrete]
    type = ComputeLinearViscoelasticStress
    block = 2
  []
  [logcreep_concrete]
    type = ConcreteLogarithmicCreepModel
    block = 2
    youngs_modulus = 30e9
    poissons_ratio = 0.2
    recoverable_youngs_modulus = 40e9
    recoverable_viscosity = 2.0
    long_term_viscosity = 2.5
    long_term_characteristic_time = 2.0
    humidity = rh
    drying_creep_viscosity = 20.0
  []
  [shrinkage]
    type = ConcreteDryingShrinkage
    block = 2
    eigenstrain_name = shrinkage
    humidity = rh
    drying_shrinkage_coefficient = -6.0e-4
    exponent = 1
  []
[]

[UserObjects]
  [visco_update]
    type = LinearViscoelasticityManager
    viscoelastic_model = logcreep_concrete
    block = 2
  []
[]

[Postprocessors]
  [conc_max_hoop_stress]
    type = ElementExtremeValue
    variable = hoop_stress
    block = 2
    value_type = max
  []
  [conc_avg_hoop_stress]
    type = ElementAverageValue
    variable = hoop_stress
    block = 2
  []
  [steel_inner_hoop_strain]
    type = SideAverageValue
    variable = hoop_strain
    boundary = steel_inner
  []
  [steel_avg_hoop_stress]
    type = ElementAverageValue
    variable = hoop_stress
    block = 1
  []
  [conc_avg_rh]
    type = ElementAverageValue
    variable = rh
    block = 2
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
  nl_rel_tol = 1e-9
  nl_abs_tol = 1e-8
  dt = 1.0
  end_time = 28.0
[]

[Outputs]
  exodus = true
  csv = true
[]
