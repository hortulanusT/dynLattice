#!/usr/bin/python3

# TEST 3d: penalty = "auto" must be the stiffness from Hertz theory, 0.75 E* R, between two rods and between a rod and
# a rigid plate (twice as stiff).
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

YOUNG = 1e4
POISSON = 0.3
RADIUS = 0.05  # contact radius
GAP_RODS = 0.12  # between the tips at the start
GAP_PLATE = 0.08  # between the top of rod B and the plate
K_PLATE = 0.75 * YOUNG / (1. - POISSON**2) * RADIUS
K_RODS = K_PLATE / 2.
STIFF_TOL = 1e-3
ENERGY_TOL = 0.01

# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/contact/test3d/result.log", "w")

test_passed = False

try:
  data = np.loadtxt("tests/contact/test3d/disp.csv", delimiter=",", ndmin=2)
  time, contact_energy, tip_a, tip_b, top_b, reaction = data[:, [0, 4, 5, 6, 7, 8]].T
  overlap_rods = 2. * RADIUS - (GAP_RODS + tip_b - tip_a)
  overlap_plate = RADIUS - (GAP_PLATE - top_b)

  # clearly closed contacts, one at a time
  rods = (overlap_rods > 1e-3 * RADIUS) & (overlap_plate < 0.)
  plate = (overlap_plate > 1e-3 * RADIUS) & (overlap_rods < 0.)
  assert rods.sum() > 10 and plate.sum() > 10, "the rods do not touch each other and the plate"
  stiff_rods = 2. * contact_energy[rods] / overlap_rods[rods]**2
  stiff_plate = np.abs(reaction[plate]) / overlap_plate[plate]
  rods_error = np.abs(stiff_rods / K_RODS - 1.).max()
  plate_error = np.abs(stiff_plate / K_PLATE - 1.).max()
  total_energy = data[:, 1] + data[:, 2]
  energy_error = np.abs(total_energy / total_energy[0] - 1.).max()

  print(f"  stiffness between the rods {stiff_rods.mean():.2f} (Hertz {K_RODS:.2f}), largest error {rods_error:.2e}, "
        f"rod and plate {stiff_plate.mean():.2f} (Hertz {K_PLATE:.2f}), {plate_error:.2e} (limit {STIFF_TOL})", file=LOG)
  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)

  fig, axes = plt.subplots(figsize=(16 / 3, 6))
  limit = 1.1 * max(overlap_rods.max(), overlap_plate.max())
  axes.plot(overlap_rods[rods], stiff_rods * overlap_rods[rods], "o", ms=4, label="two rods")
  axes.plot(overlap_plate[plate], np.abs(reaction[plate]), "s", ms=4, label="rod and rigid plate")
  axes.plot([0., limit], [0., K_RODS * limit], "k--", label="reference: 0.75 E* R")
  axes.plot([0., limit], [0., K_PLATE * limit], "k--")
  axes.set_xlabel("overlap")
  axes.set_ylabel("contact force")
  axes.set_title("penalty = \"auto\"; dashed: from Hertz theory")
  axes.legend(fontsize=7)

  test_passed = rods_error <= STIFF_TOL and plate_error <= STIFF_TOL and energy_error <= ENERGY_TOL
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 3d PASSED", "green"))

  with PdfPages("tests/contact/test3d/result.pdf") as pdf:
    fig.tight_layout()
    pdf.savefig(fig)
    fig.savefig("tests/contact3d_result.png")
else:
  print(colored("CONTACT TEST 3d FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test3d/result.log)")
  sys.exit(1)
