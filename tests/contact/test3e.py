#!/usr/bin/python3

# TEST 3e: test 3a with the default time step: a stiff contact must not create energy.
import sys

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

PENALTY = 1e5
TIP_MASS = np.pi * 0.02**2 * 0.1 / 2.  # half an element
CONTACT_STEP = 0.4 * 2. / np.sqrt(PENALTY / TIP_MASS)  # longest step while the tips touch
GAP = 0.12  # between the tips at the start
ENERGY_TOL = 0.05  # about 0.03; several times the start with a step that is only stable

# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/contact/test3e/result.log", "w")

test_passed = False

try:
  data = np.loadtxt("tests/contact/test3e/disp.csv", delimiter=",", ndmin=2)
  time, step = data[:, 0], data[:, 3]
  gap = GAP + data[:, 5] - data[:, 4]
  total_energy = data[:, 1] + data[:, 2]
  energy_error = np.abs(total_energy / total_energy[0] - 1.).max()

  print(f"  smallest gap of the tips {gap.min():.4f} (contact distance 0.1), final gap {gap[-1]:.4f}", file=LOG)
  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)
  print(f"  time step, smallest {step.min():.2e} (limit in contact {CONTACT_STEP:.2e}), before the contact {step[0]:.2e}, "
        f"at the end {step[-1]:.2e}", file=LOG)

  fig, axes = plt.subplots(figsize=(16 / 3, 6))
  axes.plot(time, total_energy / total_energy[0], label="simulation")
  axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  axes.set_xlabel("t")
  axes.set_ylabel("(E_pot + E_kin) / E_0")
  axes.set_title("energy, default time step; dashed: conserved (exact)")
  axes.legend(fontsize=7)

  test_passed = (0. < gap.min() < 0.1 and gap[-1] > 0.1 and energy_error <= ENERGY_TOL
                 and step.min() <= CONTACT_STEP and abs(step[-1] / step[0] - 1.) <= 1e-6)
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 3e PASSED", "green"))

  with PdfPages("tests/contact/test3e/result.pdf") as pdf:
    fig.tight_layout()
    pdf.savefig(fig)
    fig.savefig("tests/contact3e_result.png")
else:
  print(colored("CONTACT TEST 3e FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test3e/result.log)")
  sys.exit(1)
