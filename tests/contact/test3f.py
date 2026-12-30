#!/usr/bin/python3

# TEST 3f: two free rods with damping in the contact, against the exact rebound of two masses with a spring and a dashpot
# that never pulls (Schwager, Poeschel 2007).
import sys
from pathlib import Path

import numpy as np
from matplotlib import pyplot as plt
from termcolor import colored

sys.path.insert(0, str(Path(__file__).parent))
from contact_state import linear_momentum, read_state

OUT = "tests/contact/test3f"
RHO_A = np.pi * 0.02**2
# the input refers to the masses of the two contact nodes; each has half of its rod, so the damping of the rods as a whole
# is smaller by sqrt(2)
XI = 0.15 / np.sqrt(2.)
REBOUND_TOL = 0.01
ENERGY_TOL = 2e-3  # whole run, with the penalty energy and the energy lost in the contact


def restitution(xi):
  """Velocity after over before the hit, for a damping of xi < 1 / sqrt(2) of critical: the rods part when the force is
  back at zero, before the overlap is."""
  w = np.sqrt(1. - xi**2)
  return np.exp(-xi / w * (np.pi - np.arctan(2. * xi * w / (1. - 2. * xi**2))))


# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open(f"{OUT}/result.log", "w")

test_passed = False

try:
  times, pos_a, vel_a, pos_b, vel_b = read_state(
      f"{OUT}/state.gz", (0., -1.06, 0.), (0., -0.06, 0.), (0., 0.06, 0.), (0., 1.06, 0.), 1)
  t, e_pot, e_kin, e_visc, e_contact = np.loadtxt(f"{OUT}/disp.csv", delimiter=",").T

  momentum_a = linear_momentum(vel_a, RHO_A, 1.)[:, 1]
  momentum_b = linear_momentum(vel_b, RHO_A, 1.)[:, 1]
  momentum_error = np.abs(momentum_a + momentum_b).max() / abs(momentum_a[0])
  rebound = -momentum_a[-1] / momentum_a[0]
  energy_error = np.abs((e_pot + e_kin + e_visc) / e_kin[0] - 1.).max()

  print(f"  rebound {rebound:.4f}, exact {restitution(XI):.4f} (limit +- {REBOUND_TOL}), total momentum largest "
        f"{momentum_error:.2e}", file=LOG)
  print(f"  energy with the loss in the damping, largest deviation {energy_error:.2e} (limit {ENERGY_TOL}); lost "
        f"{e_visc[-1] / e_kin[0]:.4f}, exact {1. - restitution(XI)**2:.4f}", file=LOG)

  fig, (momentum_axes, energy_axes) = plt.subplots(1, 2, figsize=(32 / 3, 6))
  momentum_axes.plot(times, momentum_a / momentum_a[0], label="rod A")
  momentum_axes.plot(times, momentum_b / momentum_a[0], label="rod B")
  momentum_axes.axhline(-restitution(XI), color="k", ls="--", label="reference after the impact: exact")
  momentum_axes.axhline(restitution(XI), color="k", ls="--")
  momentum_axes.set_xlabel("t")
  momentum_axes.set_ylabel("momentum in y / start of rod A")
  momentum_axes.set_title("momentum; dashed: exact after the impact")
  momentum_axes.legend(fontsize=7)
  energy_axes.plot(t, e_kin / e_kin[0], label="kinetic")
  energy_axes.plot(t, e_pot / e_kin[0], label="potential, with the contact")
  energy_axes.plot(t, e_visc / e_kin[0], label="lost in the damping")
  energy_axes.plot(t, (e_pot + e_kin + e_visc) / e_kin[0], label="sum")
  energy_axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  energy_axes.set_xlabel("t")
  energy_axes.set_ylabel("energy / E_0")
  energy_axes.set_title("energy; dashed: conserved (exact)")
  energy_axes.legend(fontsize=7)

  test_passed = (abs(rebound - restitution(XI)) <= REBOUND_TOL and momentum_error <= 1e-6 and energy_error <= ENERGY_TOL
                 and np.abs(e_visc - e_contact).max() <= 1e-12 * e_kin[0])
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 3f PASSED", "green"))

  fig.tight_layout()
  fig.savefig(f"{OUT}/result.pdf")
  fig.savefig("tests/contact3f_result.png")
else:
  print(colored("CONTACT TEST 3f FAILED", "red", attrs=["bold"]) + f" (details: {OUT}/result.log)")
  sys.exit(1)
