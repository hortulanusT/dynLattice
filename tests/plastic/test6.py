#!/usr/bin/python3

# TEST 6: cantilever under an end moment beyond yield with adaptive load steps, against the exact solution of the stress
# resultant model. The first load step (20 times the whole load) is far too large: it has to be rejected and undone.
import sys

import numpy as np
from matplotlib import pyplot as plt
from termcolor import colored

LENGTH = 0.1
RADIUS = 1e-3
BULK, SHEAR = 164.210e9, 80.193e9
BENDING_STIFFNESS = 9 * BULK * SHEAR / (3 * BULK + SHEAR) * np.pi / 4 * RADIUS**4
YIELD_MOMENT = 0.62              # yield surface of test 3, bending
HARDENING_MOMENT = 16015e-6      # hardening tensor of test 3, bending entry (Herrnboeck et al. 2023, Eq. 44)
LOAD = 0.8                       # end moment at loadScale = 1, as in tests/plastic/test6.pro

EXACT_TOL = 0.01                 # end rotation in every accepted load step


def exact_rotation(moment):
  """End rotation: the moment, and so the curvature, is constant along the rod. With a single nonzero component the yield
  surface is |m| = m_y + H xi."""
  plastic = np.maximum(moment - YIELD_MOMENT, 0.) / HARDENING_MOMENT
  return (moment / BENDING_STIFFNESS + plastic) * LENGTH


# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/plastic/test6/result.log", "w")

test_passed = False

try:
  disp = np.loadtxt("tests/plastic/test6/disp.csv", delimiter=",", ndmin=2)
  resp = np.loadtxt("tests/plastic/test6/resp.csv", delimiter=",", ndmin=2)

  # one row per accepted load step
  rotation, moment = np.abs(disp[:, 5]), np.abs(resp[:, 5])
  error = np.abs(rotation / exact_rotation(moment) - 1.)

  rejected = moment[0] < LOAD
  complete = moment[-1] > 0.99 * LOAD

  for m, r, e in zip(moment, rotation, error):
    print(f"  moment {m:.4f}: end rotation {r:.5f}, exact {exact_rotation(m):.5f} ({e * 100:.2f} %)", file=LOG)
  print(f"  first load step (20 times the whole load) rejected: {rejected}, whole load reached: {complete}", file=LOG)
  print(f"  largest error of the end rotation: {error.max() * 100:.2f} % (limit {EXACT_TOL * 100:.0f} %)", file=LOG)

  plt.figure(figsize=(16 / 3, 6))
  fine = np.linspace(0., moment.max(), 500)
  plt.plot(rotation, moment, "o", ms=4, label="simulation, accepted load steps")
  plt.plot(exact_rotation(fine), fine, "k--", label="reference: exact solution of the stress resultant model")
  plt.xlabel("end rotation [rad]")
  plt.ylabel("end moment [N m]")
  plt.title("cantilever under an end moment, adaptive load steps")
  plt.legend(fontsize=7)

  test_passed = bool(rejected and complete and error.max() <= EXACT_TOL)
except Exception as e:
  print(e)

if test_passed:
  print(colored("PLASTIC TEST 6 PASSED", "green"))

  plt.tight_layout()
  plt.savefig("tests/plastic/test6/result.pdf")
  plt.savefig("tests/plastic6_result.png")
else:
  print(colored("PLASTIC TEST 6 FAILED", "red", attrs=["bold"]) + " (details: tests/plastic/test6/result.log)")
  sys.exit(1)
