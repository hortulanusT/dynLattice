#!/usr/bin/python3

# TEST 3c: rod A of test 3a against a plate on the symmetry plane must move as it did against rod B.
# Its sideways velocity must stay (no friction), and the plate reaction must give the change of momentum.
import sys
from pathlib import Path

import numpy as np
import pandas as pd
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

sys.path.insert(0, str(Path(__file__).parent))
from contact_state import linear_momentum

MASS = np.pi * 0.02**2 * 1.  # rod A
SIDEWAYS = (0.3, 0.2)  # velocity in x and z
NODES = [0] + list(range(4, 13)) + [1]  # along rod A: the same labels in tests 3a and 3c
# the same as test 3a up to round-off, which the contact amplifies (to about 1e-6 in the velocities)
MOTION_TOL = 1e-4  # displacement and velocity
SAME_TOL = 1e-5  # relative: time step and energy
SIDE_TOL = 1e-6
ENERGY_TOL = 1e-3
IMPULSE_TOL = 1e-3  # plate reaction of every step against the change of momentum
STEP_TOL = 0.2

# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/contact/test3c/result.log", "w")


def rod_a(case, label, dof):
  """(time, node) of one dof of rod A from the state file of a case."""
  data = pd.read_csv(f"tests/contact/{case}/state.gz", index_col=["time", "label"], skipinitialspace=True)
  frame = data.xs(label, level="label")
  return frame.index.to_numpy(), frame[[f"{dof}[{node}]" for node in NODES]].to_numpy()


test_passed = False

try:
  times, disp_y = rod_a("test3c", "disp", "dy")
  times_a, disp_y_a = rod_a("test3a", "disp", "dy")
  velo_y = rod_a("test3c", "velo", "dy")[1]
  velo_y_a = rod_a("test3a", "velo", "dy")[1]
  steps = np.loadtxt("tests/contact/test3c/disp.csv", delimiter=",", ndmin=2)
  steps_a = np.loadtxt("tests/contact/test3a/disp.csv", delimiter=",", ndmin=2)

  # the same motion, time steps and energy (test 3a has two rods, and nothing moves sideways there)
  assert len(times) == len(times_a) and len(steps) == len(steps_a), "other time steps than test 3a"
  motion_error = max(np.abs(disp_y - disp_y_a).max(), np.abs(velo_y - velo_y_a).max())
  step_error = np.abs(steps[:, 3] / steps_a[:, 3] - 1.).max()
  total_energy = steps[:, 1] + steps[:, 2]
  side_energy = 0.5 * MASS * (SIDEWAYS[0]**2 + SIDEWAYS[1]**2)
  half_a = 0.5 * (steps_a[:, 1] + steps_a[:, 2])
  same_energy_error = np.abs((total_energy - side_energy) / half_a - 1.).max()
  energy_error = np.abs(total_energy / total_energy[0] - 1.).max()

  # no friction: the sideways motion stays
  side_error = 0.
  for dof, speed in zip(("dx", "dz"), SIDEWAYS):
    side_error = max(side_error, np.abs(rod_a("test3c", "velo", dof)[1] / speed - 1.).max(),
                     np.abs(rod_a("test3c", "disp", dof)[1] - speed * times[:, None]).max())

  # the plate reaction is the only outer force on the rod in y
  momentum = linear_momentum(velo_y, MASS, 1. / (len(NODES) - 1))
  reaction = steps[:, 4]
  impulse = np.sum(0.5 * (reaction[1:] + reaction[:-1]) * np.diff(steps[:, 0]))
  impulse_error = abs(impulse / (momentum[-1] - momentum[0]) - 1.)
  step = steps[:, 3] / steps[0, 3]

  print(f"  difference to test 3a: motion {motion_error:.2e} (limit {MOTION_TOL}), time step {step_error:.2e}, "
        f"energy {same_energy_error:.2e} (limit {SAME_TOL})", file=LOG)
  print(f"  sideways velocity and displacement, largest error {side_error:.2e} (limit {SIDE_TOL})", file=LOG)
  print(f"  momentum of the rod at the end {momentum[-1] / momentum[0]:+.3f} of its start, impulse of the plate "
        f"reaction off by {impulse_error:.2e} (limit {IMPULSE_TOL})", file=LOG)
  print(f"  energy, largest deviation from the start {energy_error:.2e} (limit {ENERGY_TOL})", file=LOG)
  print(f"  time step, smallest {step.min():.3f} of the one before the contact (limit {STEP_TOL}), "
        f"at the end {step[-1]:.3f} (back to 1)", file=LOG)

  fig_a, motion_axes = plt.subplots(figsize=(16 / 3, 6))
  motion_axes.plot(times_a, disp_y_a[:, 1], label="test 3a: against rod B")
  motion_axes.plot(times, disp_y[:, 1], "k:", label="test 3c: against the plate")
  motion_axes.set_xlabel("t")
  motion_axes.set_ylabel("displacement of the tip in y")
  motion_axes.set_title("tip of rod A")
  motion_axes.legend(fontsize=7)
  fig_b, reaction_axes = plt.subplots(figsize=(16 / 3, 6))
  reaction_axes.plot(steps[:, 0], reaction, label="plate.resp.dy")
  reaction_axes.set_xlabel("t")
  reaction_axes.set_ylabel("plate reaction in y")
  reaction_axes.set_title("plate reaction")
  reaction_axes.legend(fontsize=7)
  fig_c, energy_axes = plt.subplots(figsize=(16 / 3, 6))
  energy_axes.plot(steps[:, 0], total_energy / total_energy[0], label="simulation")
  energy_axes.axhline(1., color="k", ls="--", label="reference: energy conserved")
  energy_axes.set_xlabel("t")
  energy_axes.set_ylabel("(E_pot + E_kin) / E_0")
  energy_axes.set_title("energy; dashed: conserved (exact)")
  energy_axes.legend(fontsize=7)

  test_passed = (motion_error <= MOTION_TOL and max(step_error, same_energy_error) <= SAME_TOL
                 and side_error <= SIDE_TOL and impulse_error <= IMPULSE_TOL and energy_error <= ENERGY_TOL
                 and reaction.min() < 0. and reaction.max() <= 1e-9 * abs(reaction.min())
                 and step.min() <= STEP_TOL and abs(step[-1] - 1.) <= 1e-6)
except Exception as e:
  print(e)

if test_passed:
  print(colored("CONTACT TEST 3c PASSED", "green"))

  with PdfPages("tests/contact/test3c/result.pdf") as pdf:
    for fig, tag in [(fig_a, "a"), (fig_b, "b"), (fig_c, "c")]:
      fig.tight_layout()
      pdf.savefig(fig)
      fig.savefig(f"tests/contact3c_{tag}_result.png")
else:
  print(colored("CONTACT TEST 3c FAILED", "red", attrs=["bold"]) + " (details: tests/contact/test3c/result.log)")
  sys.exit(1)
