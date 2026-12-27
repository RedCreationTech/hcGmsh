"""Prepare or check the E07D static two-tetrahedron reference, without submitting jobs."""
import argparse
import csv
from pathlib import Path
import re
import shutil


def prepare(source, target):
    target.mkdir(parents=True, exist_ok=True)
    text = (source / 'imported.i').read_text()
    text, count = re.subn(r'(?m)^  file = .*/mesh\.msh$', '  file = mesh.msh', text)
    assert count == 1 and text.count('type = DirichletBC') == 6
    assert text.count('type = ConstantPointSource') == 1 and 'value = 10000\n' in text
    assert "block = 'LEFT.BODY RIGHT.BODY'" in text and 'block = RIGHT.BODY' in text
    assert 'dt = 0.25' in text and 'end_time = 1\n' in text
    shutil.copyfile(source / 'mesh.msh', target / 'mesh.msh')
    (target / 'imported.i').write_text(text)
    text = text.replace('[Materials]\n', '''[Materials]
  [stress]
    type = ComputeLinearElasticStress
  []
''').replace('[Executioner]\n', '''[Executioner]
  solve_type = PJFNK
  nl_rel_tol = 1e-10
  nl_abs_tol = 1e-06
  petsc_options_iname = -pc_type
  petsc_options_value = lu
''')
    text += '''
[GlobalParams]
  displacements = 'disp_x disp_y disp_z'
[]

[Physics/SolidMechanics/QuasiStatic/solid]
  add_variables = true
  strain = SMALL
  generate_output = 'stress_xx stress_yy stress_zz'
  save_in = 'resid_x resid_y resid_z'
[]

[AuxVariables]
  [resid_x]
  []
  [resid_y]
  []
  [resid_z]
  []
[]

[Postprocessors]
  [left_reaction]
    type = NodalSum
    variable = resid_z
    boundary = BASE
  []
  [right_reaction]
    type = NodalSum
    variable = resid_z
    boundary = JOINT
  []
  [tip_z]
    type = NodalSum
    variable = disp_z
    boundary = TOP
  []
[]

[Outputs]
  [field_exodus]
    type = Exodus
    execute_on = 'initial timestep_end'
  []
  [history_csv]
    type = CSV
    execute_on = 'initial timestep_end'
  []
[]
'''
    (target / 'model.i').write_text(text)


def verify(folder):
    from netCDF4 import Dataset, chartostring
    import numpy as np

    with (folder / 'history.csv').open() as stream:
        rows = list(csv.DictReader(stream))
    times = np.arange(5) / 4
    force = np.array([0., 1., 1., 1., 1.]) * 10000
    # A unit-height, unit-leg tetrahedron, base fixed in all three directions.
    # Kzz = (lambda + 2*mu) * volume / height**2
    nu = .3
    stiffness = 210e9 * (1 - nu) / ((1 + nu) * (1 - 2 * nu)) / 6
    u = force / stiffness
    history = np.array([[float(row[k]) for k in
                         ('time', 'left_reaction', 'right_reaction', 'tip_z')] for row in rows])
    np.testing.assert_array_equal(history[:, 0], times)
    np.testing.assert_allclose(history[:, 1], 0., atol=1e-6)
    np.testing.assert_allclose(history[:, 2], -force, rtol=0, atol=1e-6)
    np.testing.assert_allclose(history[:, 3], u, rtol=0, atol=1e-13)
    with Dataset(folder / 'field.e') as ds:
        ds.set_auto_mask(False)
        np.testing.assert_array_equal(ds['time_whole'][:], times)
        coords = np.column_stack([ds['coord' + k][:] for k in 'xyz'])
        names = list(chartostring(ds['name_nod_var'][:]))
        stress = list(chartostring(ds['name_elem_var'][:])).index('stress_zz') + 1

        def vector(prefix):
            indices = [names.index(prefix + k) + 1 for k in 'xyz']
            return np.stack([ds[f'vals_nod_var{i}'][:] for i in indices], axis=-1)

        disp, residual = vector('disp_'), vector('resid_')
        tip, = np.flatnonzero(np.isclose(coords, [0., 2., 1.], atol=1e-12).all(axis=1))
        fixed = coords[:, 2] == 0
        assert len(coords) == 8 and fixed.sum() == 6
        expected = np.zeros_like(disp)
        expected[:, tip, 2] = u
        np.testing.assert_allclose(disp, expected, rtol=0, atol=1e-13)
        for block in (1, 2):
            nodes = ds[f'connect{block}'][:].reshape(-1) - 1
            zz = ds[f'vals_elem_var{stress}eb{block}'][:].reshape(-1)
            np.testing.assert_allclose(zz, 6 * force if tip in nodes else 0., rtol=0, atol=1e-5)
            base = nodes[fixed[nodes]]
            np.testing.assert_allclose(residual[:, base, 2].sum(axis=1),
                                       history[:, 2 if tip in nodes else 1], rtol=0, atol=1e-6)
    balance = residual[:, fixed].sum(axis=1)
    balance[:, 2] += force
    np.testing.assert_allclose(balance, 0., atol=1e-6)
    print(f'E07D PASS {len(times)} frames, tip_z={u[-1]:.12g} m, stress_zz=60000 Pa, '
          f'max displacement error={np.abs(disp - expected).max():.4g} m, '
          f'max force imbalance={np.abs(balance).max():.4g} N')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    parser.add_argument('--prepare', type=Path, metavar='TOUR_DIRECTORY')
    args = parser.parse_args()
    if args.prepare:
        prepare(args.prepare, args.folder)
    else:
        verify(args.folder)
