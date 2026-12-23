#!/usr/bin/python3

# TEST 4a: a rigid striker hits an elastic rod and slows down exponentially, until the wave returns from the clamp.
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

SPEED = -0.1  # of the striker at the start
ROD_MASS = np.pi * 0.02**2 * 1.  # also the mass of the striker
TAU = 0.01  # L / c, the time constant of a body with the mass of the rod
WINDOW = (1e-3, 0.018)  # after the hit, before the wave returns at 2 L / c = 0.02
VELO_TOL = 0.03  # of SPEED
ENERGY_TOL = 1e-2

# details of the checks; on screen only PASSED or FAILED
LOG = open("tests/contact/test4a/result.log", "w")

test_passed = False

try:
  data = np.loadtxt("tests/contact/test4a/disp.csv", delimiter=",", ndmin=2)
  t = data[:, 0]
  window = (t > WINDOW[0]) & (t < WINDOW[1])
  early = t < 2. * TAU
  velo = data[:, 3] / SPEED
  exact = np.exp(-t / TAU)
  velo_error = np.abs(velo - exact)[window].max()

  total_energy = (data[:, 1] + data[:, 2]) / (0.5 * ROD_MASS * SPEED**2)
  energy_error = np.abs(total_energy - 1.).max()

  print(f"  velocity of the striker, largest error {velo_error:.2e} (limit {VELO_TOL})", file=LOG)
  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)

  fig_a, velo_axes = plt.subplots(figsize=(8, 6))
  velo_axes.plot(t, velo, label="striker")
  velo_axes.plot(t[early], exact[early], "k--", label="exact, until the wave returns")
  velo_axes.set_xlabel("t")
  velo_axes.set_ylabel("velocity / initial velocity of the striker")
  velo_axes.legend(fontsize=7)
  fig_b, energy_axes = plt.subplots(figsize=(8, 6))
  energy_axes.plot(t, total_energy, label="simulation")
  energy_axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  energy_axes.set_xlabel("t")
  energy_axes.set_ylabel("(E_pot + E_kin) / E_0")
  energy_axes.set_title("energy")
  energy_axes.legend(fontsize=7)

  test_passed = t[-1] >= 0.05 and velo_error <= VELO_TOL and energy_error <= ENERGY_TOL
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 4a PASSED", "green"))

  with PdfPages("tests/contact/test4a/result.pdf") as pdf:
    for fig, tag in [(fig_a, "a"), (fig_b, "b")]:
      fig.tight_layout()
      pdf.savefig(fig)
      fig.savefig(f"tests/contact4a_{tag}_result.png")
else:
  print(colored("CONTACT TEST 4a FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test4a/result.log)")
  sys.exit(1)
