#!/usr/bin/python3

# TEST 4: a plunger hits a re-entrant honeycomb through a strike face and bounces off again.
# Only the support acts from outside and does no work: energy and momentum must balance.
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

ENERGY_TOL = 1e-3  # of the energy at the start
IMPULSE_TOL = 1e-6  # of the momentum at the start
START_GAP = 5e-3  # between plunger and face
FINAL_GAP = 1e-3

# details of the checks; on screen only PASSED or FAILED
LOG = open("tests/transient/test4/result.log", "w")

test_passed = False

try:
  data = np.loadtxt("tests/transient/test4/disp.gz", delimiter=",", ndmin=2)
  t, e_pot, e_diss, e_kin, momentum = data[:, :5].T
  plunger_disp, plunger_velo, face_disp, face_velo, support, compression = data[:, 5:11].T
  ms = 1e3 * t

  total_energy = (e_pot + e_diss + e_kin) / (e_pot + e_diss + e_kin)[0]
  energy_error = np.abs(total_energy - 1.).max()

  # the support force is the only outer force in y
  impulse = np.concatenate([[0.], np.cumsum(0.5 * (support[1:] + support[:-1]) * np.diff(t))])
  impulse_error = np.abs((momentum - momentum[0] - impulse) / momentum[0]).max()
  gap = START_GAP + plunger_disp - face_disp

  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)
  print(f"  momentum minus impulse of the support, largest deviation {impulse_error:.2e} (limit {IMPULSE_TOL})", file=LOG)
  print(f"  largest compression {compression.max():.3f}, at the end: t {t[-1]:.3e}, gap {gap[-1]:.2e}, "
        f"plunger velocity {plunger_velo[-1]:.2f}", file=LOG)

  fig_a, (gap_axes, velo_axes) = plt.subplots(2, 1, sharex=True, figsize=(8, 6))
  gap_axes.plot(ms, 100. * compression, label="compression of the lattice [%]")
  gap_axes.plot(ms, 1e3 * gap, label="gap between plunger and face [mm]")
  gap_axes.legend(fontsize=7)
  velo_axes.plot(ms, face_velo, lw=0.5, label="strike face")
  velo_axes.plot(ms, plunger_velo, label="plunger")
  velo_axes.set_xlabel("t [ms]")
  velo_axes.set_ylabel("velocity [m/s]")
  velo_axes.legend(fontsize=7)
  fig_b, (energy_axes, momentum_axes) = plt.subplots(2, 1, sharex=True, figsize=(8, 6))
  for energy, name in ((e_pot + e_diss + e_kin, "total"), (e_kin, "kinetic"), (e_diss, "dissipated"), (e_pot, "potential")):
    energy_axes.plot(ms, energy, label=name)
  energy_axes.set_ylabel("energy [J]")
  energy_axes.legend(fontsize=7)
  momentum_axes.plot(ms, momentum, label="momentum")
  momentum_axes.plot(ms, momentum[0] + impulse, "k--", label="start + impulse of the support")
  momentum_axes.set_xlabel("t [ms]")
  momentum_axes.set_ylabel("momentum in y [Ns]")
  momentum_axes.legend(fontsize=7)

  test_passed = (energy_error <= ENERGY_TOL and impulse_error <= IMPULSE_TOL
                 and plunger_velo[-1] > 0. and gap[-1] >= FINAL_GAP)
except Exception as e:
  print(e)

if test_passed:
  print(colored("TRANSIENT TEST 4 PASSED", "green"))

  with PdfPages("tests/transient/test4/result.pdf") as pdf:
    for fig, tag in [(fig_a, "A"), (fig_b, "B")]:
      fig.tight_layout()
      pdf.savefig(fig)
      fig.savefig(f"tests/transient4_result{tag}.png")
else:
  print(colored("TRANSIENT TEST 4 FAILED", "red", attrs=["bold"]) + " (details: tests/transient/test4/result.log)")
  sys.exit(1)
