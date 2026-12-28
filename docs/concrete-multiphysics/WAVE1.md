# Wave 1 concrete simulations

Run from the repository root with BlackBear on PATH. Use a clean output directory for each case or remove stale output from earlier runs. The cylinder reads the tracked [contact mesh](../../templates/moose/tpl-asr-full/mesh_contact.e) by relative path. Keep that path intact if moving the inputs.

```sh
(
  set -e
  cd docs/concrete-multiphysics
  for folder in E1_hydration_thermal_stress E4_mazars_cdp_calibration E7_confined_asr_wald
  do
    (
      cd "$folder"
      for deck in *.i
      do
        blackbear-opt -i "$deck" --check-input
        blackbear-opt -i "$deck"
      done
    )
  done
  python3 verify_wave1.py
)
```

The verifier reads the default `*_out.csv` histories and E1 numbered line profiles. It replaces `verification.json` in each directory and exits nonzero on missing, incomplete, nonfinite or inconsistent data. Open `*_out.e` in ParaView for the fields. The targeted `ctest --test-dir build -R '^concrete_wave1$' --output-on-failure` uses temporary directories, running the decks when the executable is available and testing the verifier with synthetic CSVs otherwise.

## E1 · Hydration and restraint

Time is in seconds. The only difference between sections is the convection coefficient. With hydration degree `a` and `u = t / 43200`, the model uses

```text
da/dt = (1 - a) u exp(-u) exp[4000 (1/293.15 - 1/T)] / 43200
q     = 1.05e8 da/dt   W/m³
```

The initial ramp delays heat release. The remaining fraction limits the energy available as temperature increases. The adiabatic temperature rise is exactly `1.05e8 a / (2400 × 950)` K. Complete hydration would give 46.05263 K. At seven days the independent backward Euler reference gives 44.23303 K. The verifier solves the scalar energy balance at each step and checks the computed temperatures to 0.00001 K.

Both horizontal faces prevent vertical expansion. A cooler surface can be less compressed than the core while still having negative stress. Read `max_tensile_syy` as the signed maximum in Pa. The surface stress represents the outermost element. The line sampler reports elemental stresses on element boundaries, so use the Exodus cell fields to inspect jumps.

## E4 · Calibration

The [Mazars units](https://github.com/idaholab/blackbear/blob/master/test/tests/mazars_damage/mazars.i) and [localization bar](https://github.com/idaholab/blackbear/blob/master/test/tests/mazars_tensile_bar/tensile_bar.i) use Pa and m. Pseudo-time is imposed travel magnitude. The bar uses the previous step's damage for the stress update. Compare its loaded-face reaction in N with the imposed travel and inspect the two weak element layers.

The [CDP reference](https://github.com/idaholab/blackbear/blob/master/test/tests/damage_plasticity_model/uniaxial_test.i) uses MPa and a unit edge centered at zero. Both loading paths reach an axial strain magnitude of 0.005. The verifier checks the baseline peak, final stress and volumetric strain against the [upstream reference CSVs](https://github.com/idaholab/blackbear/tree/master/test/tests/damage_plasticity_model/gold). Compare the compressive volumetric strains for dilatancy factors 0.23 and 0.45.

## E7 · Confinement and time increments

All specimens use 38 °C, relative humidity 0.98 and a humidity exponent of 4. The cubes use a common compressive strength of 60 MPa to include the 50 MPa load within the stress interpolation range. This is a confinement comparison, without a fit to Wald measurements. Compare `ASR_xx`, `ASR_yy`, and `ASR_zz` separately from total strain. The first ASR increment uses the initial zero stress. The cylinder retains the template's 31 MPa strength, 20 MPa axial load and frictionless contact. Its xx, yy and zz fields are radial, axial and hoop components.

For [BlackBear #454](https://github.com/idaholab/blackbear/issues/454), the free cube schedules use 20, 5 and 1 days. The coarse schedule ends with a 5-day step. At day 365 compare the damage and volume differences from the 1-day run. Each history is also evaluated with every positive increment and with increments below 1e-6 discarded. Both calculations include the full increment crossing the initiation strain. This separates the threshold effect from integration error in the ASR kinetics. A passing report can flag increment loss. It does not certify time-step convergence.
