#!/usr/bin/python3

# TEST 4b: a rigid plunger hits a rigid face that is tied to an elastic rod: an elastic collision of two bodies, then the
# rod slows the face down as the striker of test 4a.
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

SPEED = -0.1  # of the plunger at the start
ROD_MASS = np.pi * 0.02**2 * 1.  # also the mass of the face; the plunger has three times as much
TAU = 0.01  # L / c, the time constant of a body with the mass of the rod
WINDOW = (1e-3, 0.018)  # after the hit, before the wave returns at 2 L / c = 0.02
VELO_TOL = 0.03  # of SPEED
ENERGY_TOL = 1e-2

# details of the checks; on screen only PASSED or FAILED
LOG = open("tests/contact/test4b/result.log", "w")

test_passed = False

try:
  data = np.loadtxt("tests/contact/test4b/disp.csv", delimiter=",", ndmin=2)
  t = data[:, 0]
  window = (t > WINDOW[0]) & (t < WINDOW[1])
  early = t < 2. * TAU
  face, plunger = data[:, 3] / SPEED, data[:, 4] / SPEED
  gap = data[:, 6] - data[:, 5]

  # an elastic collision of the masses 3 and 1 leaves the plunger 1/2 and gives the face 3/2 of the speed
  exact = 1.5 * np.exp(-t / TAU)
  face_error = np.abs(face - exact)[window].max()
  plunger_error = np.abs(plunger - 0.5)[window].max()

  total_energy = (data[:, 1] + data[:, 2]) / (0.5 * 3. * ROD_MASS * SPEED**2)
  energy_error = np.abs(total_energy - 1.).max()

  print(f"  velocity of the face, largest error {face_error:.2e} (limit {VELO_TOL})", file=LOG)
  print(f"  velocity of the plunger, largest error {plunger_error:.2e} (limit {VELO_TOL})", file=LOG)
  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)
  print(f"  smallest gap between plunger and face after the hit {gap[window].min():.2e} (must stay open)", file=LOG)

  fig_a, velo_axes = plt.subplots(figsize=(8, 6))
  velo_axes.plot(t, face, label="face")
  velo_axes.plot(t, plunger, label="plunger")
  velo_axes.plot(t[early], exact[early], "k--", label="exact, until the wave returns")
  velo_axes.plot(t[early], 0.5 * np.ones_like(t[early]), "k--")
  velo_axes.set_xlabel("t")
  velo_axes.set_ylabel("velocity / initial velocity of the plunger")
  velo_axes.legend(fontsize=7)
  fig_b, energy_axes = plt.subplots(figsize=(8, 6))
  energy_axes.plot(t, total_energy, label="simulation")
  energy_axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  energy_axes.set_xlabel("t")
  energy_axes.set_ylabel("(E_pot + E_kin) / E_0")
  energy_axes.set_title("energy")
  energy_axes.legend(fontsize=7)

  test_passed = (t[-1] >= 0.05 and max(face_error, plunger_error) <= VELO_TOL and energy_error <= ENERGY_TOL
                 and gap[window].min() > 0.)
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 4b PASSED", "green"))

  with PdfPages("tests/contact/test4b/result.pdf") as pdf:
    for fig, tag in [(fig_a, "a"), (fig_b, "b")]:
      fig.tight_layout()
      pdf.savefig(fig)
      fig.savefig(f"tests/contact4b_{tag}_result.png")
else:
  print(colored("CONTACT TEST 4b FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test4b/result.log)")
  sys.exit(1)
