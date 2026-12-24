#!/usr/bin/python3

# TEST 7: axial wave in a bar with Kelvin-Voigt damping, exact solution as a sum over the modes of the bar
import sys
from pathlib import Path

import numpy as np
from matplotlib import pyplot as plt
from termcolor import colored

sys.path.insert(0, str(Path(__file__).parent.parent))
from metrics import relative_L2

OUT = "tests/integrator/test7"
STRAIN = 1e-3     # F / (E A)
FORCE = STRAIN * np.pi * 0.01**2
DAMPING = 0.05    # damping time tau
END = 4.          # one cycle of the wave, 4 L / c
OMEGA = 2. / 0.01  # highest frequency of an element, lumped mass

# the runs, listed in tests/testing.mk
SCHEMES = {"LeapFrog": "leap-frog", "Milne": "MilneDevice", "ode23": "EmbeddedRK ode23", "ode45": "EmbeddedRK ode45"}
TIP_TOL = 2e-3       # relative L2 of the displacement of the loaded end
REACTION_TOL = 5e-3  # relative L2 of the reaction at the fixed end, which includes the damping force
ENERGY_TOL = 2e-3    # work of the force against potential + kinetic + viscous energy, of the largest work
STEP_TOL = 1e-6      # step of LeapFrog against cflFactor x critical step


def exact(t):
  """Tip displacement / (F L / (E A)) and reaction / F; mode n: g'' + tau w^2 g' + w^2 g = 0, g(0) = 1, g'(0) = 0."""
  tip, reaction = np.ones_like(t), np.ones_like(t)
  for n in range(1, 2001):
    w = (n - 0.5) * np.pi
    root = np.sqrt((0.5 * DAMPING * w**2)**2 - w**2 + 0j)
    r1, r2 = -0.5 * DAMPING * w**2 + root, -0.5 * DAMPING * w**2 - root
    g = ((r1 * np.exp(r2 * t) - r2 * np.exp(r1 * t)) / (r1 - r2)).real
    dg = (r1 * r2 * (np.exp(r2 * t) - np.exp(r1 * t)) / (r1 - r2)).real
    tip -= 2. / w**2 * g
    reaction -= 2. * (-1)**(n + 1) / w * (g + DAMPING * dg)
  return tip, reaction


# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open(f"{OUT}/result.log", "w")

test_passed = True

try:
  fig, (tip_axes, reaction_axes) = plt.subplots(1, 2, figsize=(32 / 3, 6))
  for name, label in SCHEMES.items():
    t, tip, e_pot, e_kin, e_visc, reaction = np.loadtxt(f"{OUT}/{name}.csv", delimiter=",", skiprows=1).T
    exact_tip, exact_reaction = exact(t)
    tip_error = relative_L2(tip / STRAIN, exact_tip)
    reaction_error = relative_L2(np.abs(reaction) / FORCE, exact_reaction)
    work = FORCE * tip
    energy_error = np.abs(work - e_pot - e_kin - e_visc).max() / work.max()

    ok = tip_error <= TIP_TOL and reaction_error <= REACTION_TOL and energy_error <= ENERGY_TOL and t[-1] >= END - 0.01
    test_passed = test_passed and ok
    print(f"  {name}: tip error {tip_error:.2e} (limit {TIP_TOL}), reaction error {reaction_error:.2e} (limit "
          f"{REACTION_TOL}), energy balance {energy_error:.2e} (limit {ENERGY_TOL}), lost in the damping "
          f"{e_visc[-1] / work.max():.3f} of the largest work  {'ok' if ok else 'off'}", file=LOG)
    tip_axes.plot(t, tip / STRAIN, label=label)
    reaction_axes.plot(t, np.abs(reaction) / FORCE, label=label)

  # stable up to the critical step with damping, unstable above it
  xi = 0.5 * OMEGA * DAMPING
  critical = 2. / OMEGA * (np.sqrt(1. + xi**2) - xi)
  for run, factor in [("LeapFrog", 0.99), ("cfl_101", 1.01)]:
    rows = np.loadtxt(f"{OUT}/{run}.csv", delimiter=",", skiprows=1, ndmin=2)
    step = rows[1, 0] - rows[0, 0]
    peak = np.abs(rows[:, 1]).max() / STRAIN if np.all(np.isfinite(rows[:, 1])) else np.inf
    ok = abs(step / (factor * critical) - 1.) <= STEP_TOL and (peak < 2. if factor < 1. else peak > 20.)
    test_passed = test_passed and ok
    print(f"  LeapFrog at {factor} x critical step: step {step / critical:.6f} x exact critical step, largest tip "
          f"displacement {peak:.3g} x F L / (E A)  {'ok' if ok else 'off'}", file=LOG)

  time = np.linspace(0., END, 1000)
  for axes, values, name in zip((tip_axes, reaction_axes), exact(time), ("tip displacement / (L F / (E A))", "reaction / F")):
    axes.plot(time, values, "k--", label="reference: exact")
    axes.set_xlabel("t c / L")
    axes.set_ylabel(name)
    axes.legend(fontsize=7)
  tip_axes.set_title("loaded end; dashed: exact")
  reaction_axes.set_title("fixed end; dashed: exact")
except Exception as e:
  print(e)
  test_passed = False

if test_passed:
  print(colored("INTEGRATOR TEST 7 PASSED", "green"))

  fig.tight_layout()
  fig.savefig(f"{OUT}/result.pdf")
  fig.savefig("tests/integrator7_result.png")
else:
  print(colored("INTEGRATOR TEST 7 FAILED", "red", attrs=["bold"]) + f" (details: {OUT}/result.log)")
  sys.exit(1)
