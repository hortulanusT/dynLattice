#!/usr/bin/python3

# TEST 3b: two free joints of four struts each meeting head-on. While the struts point away from the other joint, the
# joints are the closest points of all element pairs, and the contact energy is that of four springs between them (two
# elements against two, as for two nodes inside rods), whatever the number of struts.
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

PENALTY = 1e5
DISTANCE = 0.1  # contact distance, 2 x radius
START = 0.12  # distance of the joints at the start
SPRINGS = 4
FORMULA_TOL = 1e-3  # of the largest contact energy
ENERGY_TOL = 1e-3  # whole run, with the penalty energy of the contact

# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/contact/test3b/result.log", "w")

test_passed = False

try:
  t, potential, kinetic, contact, dy_a, dy_b = np.loadtxt("tests/contact/test3b/disp.csv", delimiter=",", ndmin=2).T

  distance = START + dy_b - dy_a  # joint to joint, along y by symmetry; negative: passed through
  spring = 0.5 * PENALTY * np.maximum(DISTANCE - distance, 0.)**2
  reference = SPRINGS * spring
  formula_error = np.abs(contact - reference).max() / reference.max()
  total_energy = potential + kinetic
  energy_error = np.abs(total_energy / total_energy[0] - 1.)

  print(f"  smallest distance of the joints {distance.min():.5f} (contact distance {DISTANCE}), "
        f"at the end {distance[-1]:.4f}", file=LOG)
  print(f"  contact energy against {SPRINGS} springs, largest difference {formula_error:.2e} of the largest value "
        f"(limit {FORMULA_TOL})", file=LOG)
  print(f"  energy, largest deviation from the start over the whole run {energy_error.max():.2e} "
        f"(limit {ENERGY_TOL}), at the end {energy_error[-1]:.2e}", file=LOG)

  fig_a, distance_axes = plt.subplots(figsize=(16 / 3, 6))
  distance_axes.plot(t, distance, label="simulation")
  distance_axes.axhline(DISTANCE, color="0.5", ls=":", label="contact distance (2 x contact radius)")
  distance_axes.set_xlabel("t")
  distance_axes.set_ylabel("distance of the joints")
  distance_axes.set_title("joints; dotted: contact distance")
  distance_axes.legend(fontsize=7)
  fig_b, contact_axes = plt.subplots(figsize=(16 / 3, 6))
  contact_axes.plot(t, contact, label="simulation")
  contact_axes.plot(t, reference, "k--", label="reference: 4 springs (exact)")
  contact_axes.set_xlim(t[contact > 0.].min() - 0.001, t[contact > 0.].max() + 0.001)
  contact_axes.set_xlabel("t")
  contact_axes.set_ylabel("contact energy")
  contact_axes.set_title("contact energy; dashed: 4 springs")
  contact_axes.legend(fontsize=7)
  fig_c, energy_axes = plt.subplots(figsize=(16 / 3, 6))
  # E_pot includes the penalty energy of the contact
  energy_axes.plot(t, total_energy / total_energy[0], label="simulation")
  energy_axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  energy_axes.set_xlabel("t")
  energy_axes.set_ylabel("(E_pot + E_kin) / E_0")
  energy_axes.set_title("energy; dashed: conserved (exact)")
  energy_axes.legend(fontsize=7)

  test_passed = (distance.min() > 0. and distance.min() < DISTANCE and distance[-1] > DISTANCE
                 and formula_error <= FORMULA_TOL and energy_error.max() <= ENERGY_TOL)
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 3b PASSED", "green"))

  with PdfPages("tests/contact/test3b/result.pdf") as pdf:
    for fig, tag in [(fig_a, "a"), (fig_b, "b"), (fig_c, "c")]:
      fig.tight_layout()
      pdf.savefig(fig)
      fig.savefig(f"tests/contact3b_{tag}_result.png")
else:
  print(colored("CONTACT TEST 3b FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test3b/result.log)")
  sys.exit(1)
