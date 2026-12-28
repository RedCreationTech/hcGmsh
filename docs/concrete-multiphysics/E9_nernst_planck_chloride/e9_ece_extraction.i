# E9.2 Nernst-Planck Electrochemical Chloride Extraction (ECE, 0.5 A DC equivalent)
# External anode at x=0 (phi=1.5 V, fresh anolyte c_cl=10 mol/m^3), rebar cathode at x=0.04 (phi=0 V)
# Sign check: J_i = -D_i grad(c_i) - (z_i F D_i / RT) c_i grad(phi)
# ADConservativeAdvection weak form (-grad psi, v * c) corresponds to +div(v * c)
# => v_i = mu_i * grad(phi), with mu_i = -(z_i * F / RT) * D_i:
#    Cl^- (z=-1): mu_cl = +38.9217 * 2.0e-11 = +7.78434e-10 (migrates up grad(phi) toward x=0 anode)
#    Na^+ (z=+1): mu_na = -38.9217 * 1.33e-11 = -5.17659e-10 (migrates down grad(phi) toward x=0.04 cathode)
#    H^+  (z=+1): mu_h  = -38.9217 * 9.31e-11 = -3.62361e-9

[Mesh]
  [gen]
    type = GeneratedMeshGenerator
    dim = 2
    nx = 80
    ny = 4
    xmin = 0.0
    xmax = 0.04
    ymin = 0.0
    ymax = 0.004
  []
[]

[Variables]
  [c_cl]
    order = FIRST
    family = LAGRANGE
  []
  [c_na]
    order = FIRST
    family = LAGRANGE
    initial_condition = 513.0
  []
  [c_h]
    order = FIRST
    family = LAGRANGE
    initial_condition = 1.0e-3
  []
  [phi]
    order = FIRST
    family = LAGRANGE
  []
[]

[Functions]
  [cl_init_fn]
    type = ParsedFunction
    # Abramowitz & Stegun erfc approximation (<1.5e-7 error) for 14-day ingress (2*sqrt(D*t)=0.00983707 m)
    expression = '513.0 * (0.254829592/(1+0.3275911*x/0.00983707) - 0.284496736/(1+0.3275911*x/0.00983707)^2 + 1.421413741/(1+0.3275911*x/0.00983707)^3 - 1.453152027/(1+0.3275911*x/0.00983707)^4 + 1.061405429/(1+0.3275911*x/0.00983707)^5) * exp(-(x/0.00983707)^2)'
  []
  [phi_init_fn]
    type = ParsedFunction
    expression = '0.8 * (1.0 - x / 0.04)'
  []
[]

[ICs]
  [cl_ic]
    type = FunctionIC
    variable = c_cl
    function = cl_init_fn
  []
  [phi_ic]
    type = FunctionIC
    variable = phi
    function = phi_init_fn
  []
[]

[Kernels]
  [cl_td]
    type = ADTimeDerivative
    variable = c_cl
  []
  [cl_diff]
    type = ADMatDiffusion
    variable = c_cl
    diffusivity = D_cl
  []
  [cl_migr]
    type = ADConservativeAdvection
    variable = c_cl
    velocity_material = v_cl
    upwinding_type = full
  []
  [na_td]
    type = ADTimeDerivative
    variable = c_na
  []
  [na_diff]
    type = ADMatDiffusion
    variable = c_na
    diffusivity = D_na
  []
  [na_migr]
    type = ADConservativeAdvection
    variable = c_na
    velocity_material = v_na
    upwinding_type = full
  []
  [h_td]
    type = ADTimeDerivative
    variable = c_h
  []
  [h_diff]
    type = ADMatDiffusion
    variable = c_h
    diffusivity = D_h
  []
  [h_migr]
    type = ADConservativeAdvection
    variable = c_h
    velocity_material = v_h
    upwinding_type = full
  []
  [phi_cond]
    type = ADMatDiffusion
    variable = phi
    diffusivity = kappa_eff
  []
[]

[Materials]
  [diff_props]
    type = ADGenericConstantMaterial
    prop_names = 'D_cl D_na D_h mu_cl mu_na mu_h'
    prop_values = '2.0e-11 1.33e-11 9.31e-11 7.78434e-10 -5.17659e-10 -3.62361e-9'
  []
  [v_cl_mat]
    type = ADCoupledGradientMaterial
    coupled_variable = phi
    scalar_property_factor = mu_cl
    gradient_material_name = v_cl
  []
  [v_na_mat]
    type = ADCoupledGradientMaterial
    coupled_variable = phi
    scalar_property_factor = mu_na
    gradient_material_name = v_na
  []
  [v_h_mat]
    type = ADCoupledGradientMaterial
    coupled_variable = phi
    scalar_property_factor = mu_h
    gradient_material_name = v_h
  []
  [kappa_mat]
    type = ADGenericConstantMaterial
    prop_names = 'kappa_eff'
    # Representative pore solution conductivity (S/m) for 3% NaCl concrete pore fluid
    prop_values = '0.03'
  []
[]

[BCs]
  [cl_left]
    type = ADDirichletBC
    variable = c_cl
    boundary = left
    value = 10.0
  []
  [h_left]
    type = ADDirichletBC
    variable = c_h
    boundary = left
    value = 1.0e-3
  []
  [phi_left]
    type = ADDirichletBC
    variable = phi
    boundary = left
    value = 0.8
  []
  [phi_right]
    type = ADDirichletBC
    variable = phi
    boundary = right
    value = 0.0
  []
[]

[Postprocessors]
  [cl_at_5mm]
    type = PointValue
    variable = c_cl
    point = '0.005 0.002 0'
  []
  [cl_at_10mm]
    type = PointValue
    variable = c_cl
    point = '0.010 0.002 0'
  []
  [cl_avg]
    type = ElementAverageValue
    variable = c_cl
  []
  [na_at_cathode]
    type = PointValue
    variable = c_na
    point = '0.0395 0.002 0'
  []
  [phi_left_val]
    type = SideAverageValue
    variable = phi
    boundary = left
  []
[]

[VectorPostprocessors]
  [profile]
    type = LineValueSampler
    variable = 'c_cl c_na c_h phi'
    start_point = '0.0 0.002 0.0'
    end_point = '0.04 0.002 0.0'
    num_points = 81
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
  solve_type = 'NEWTON'
  line_search = 'none'
  petsc_options_iname = '-pc_type'
  petsc_options_value = 'lu'
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-14
  nl_max_its = 15
  dt = 21600
  end_time = 1209600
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
