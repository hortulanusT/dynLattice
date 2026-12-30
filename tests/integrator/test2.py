#!/usr/bin/python3

# TEST 2: axial wave in a bar, exact d'Alembert solution
import sys
from pathlib import Path

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.backends.backend_pdf import PdfPages
from termcolor import colored

sys.path.insert(0, str(Path(__file__).parent.parent))
from metrics import relative_L2

OUT = "tests/integrator/test2"
STRAIN = 1e-3      # F / (E A)
FORCE = STRAIN * np.pi * 0.01**2
LENGTH = 1.
SPEED = 1.
ELEMENT = 0.01
END = 12.         # three cycles of the wave, 4 L / c each

# the runs, listed in tests/testing.mk; each at about the same accuracy per cost, not at the same step
SCHEMES = {"LeapFrog": "leap-frog", "Milne": "MilneDevice: Adams-Bashforth-Moulton",
           "ode23": "EmbeddedRK ode23: Bogacki-Shampine", "ode45": "EmbeddedRK ode45: Dormand-Prince"}
COLOURS = {"LeapFrog": "C0", "Milne": "C1", "ode23": "C2", "ode45": "C3"}
MASSES = [("consistent", ""), ("lumped", "_lumped")]   # the runs of the lumped mass have the suffix _lumped
TIP_TOL = 5e-3     # relative L2 of the tip displacement
FRONT_TOL = 3. * ELEMENT / SPEED   # every front at the fixed end; dispersion makes them arrive early (consistent mass) or late (lumped)

# LeapFrog with the step cflFactor x 2 / omega (cfl_run in tests/testing.mk). The highest frequency of the bar is
# 2 c / h with the lumped mass, 2 sqrt(3) c / h with the consistent mass (Krieg and Key 1973)
CRITICAL_STEP = {"consistent": ELEMENT / SPEED / np.sqrt(3.), "lumped": ELEMENT / SPEED}
STEP_TOL = 1e-6    # the step of a run against cflFactor x critical step (relative)
DIVERGED = 10.     # beyond this multiple of the exact tip amplitude 2 * STRAIN a run is unstable
EXACT_TOL = 1e-8   # lumped mass at the critical step: d'Alembert's solution is exact at the nodes (Krieg and Key 1973)
# the adaptive schemes with cflFactor (cap_* runs, consistent mass): stability limit omega dt of each, and the factor
LIMIT = {"Milne": 1., "ode23": np.sqrt(3.), "ode45": 0.997}
CAP_FACTOR = 0.99


def exact_tip(t):
  """Triangle wave: the tip moves with STRAIN * c until the reflected wave returns at 2 L / c, then back."""
  phase = np.mod(t * SPEED, 4. * LENGTH)
  return STRAIN * np.where(phase < 2. * LENGTH, phase, 4. * LENGTH - phase)


def exact_reaction(t):
  """Reaction at the fixed end over F: zero until the wave arrives at L / c, doubled by the reflection until the
  unloading wave arrives at 3 L / c, period 4 L / c."""
  phase = np.mod(t * SPEED, 4. * LENGTH)
  return np.where((phase > LENGTH) & (phase < 3. * LENGTH), 2., 0.)


def front_errors(t, reaction):
  """Fronts at the fixed end, where the reaction crosses F: the loading wave arrives at (4 k + 1) L / c, the unloading
  wave at (4 k + 3) L / c. Returns the arrival times minus the exact ones."""
  fronts = []
  for k in range(int(END * SPEED / (4. * LENGTH))):
    for exact, rising in [((4 * k + 1) * LENGTH / SPEED, True), ((4 * k + 3) * LENGTH / SPEED, False)]:
      window = np.abs(t - exact) < 0.5 * LENGTH / SPEED
      crossed = reaction[window] > FORCE if rising else reaction[window] < FORCE
      fronts.append(t[window][np.argmax(crossed)] - exact)
  return np.array(fronts)


# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open(f"{OUT}/result.log", "w")

test_passed = True

try:
  figures = []
  for mass, suffix in MASSES:
    fig_a, tip_axes = plt.subplots(figsize=(16 / 3, 6))
    fig_b, reaction_axes = plt.subplots(figsize=(16 / 3, 6))
    figures += [fig_a, fig_b]
    for name in SCHEMES:
      rows = np.loadtxt(f"{OUT}/{name}{suffix}.csv", delimiter=",", skiprows=1, ndmin=2)
      step = rows[1, 0] - rows[0, 0]
      t, tip, reaction = rows[:, 0], rows[:, 2], np.abs(rows[:, 9])

      tip_error = relative_L2(tip, exact_tip(t))
      fronts = front_errors(t, reaction)
      front_error = np.abs(fronts).max()

      ok = tip_error <= TIP_TOL and front_error <= FRONT_TOL and t[-1] >= END - 2. * step
      test_passed = test_passed and ok
      print(f"  {name}, {mass} mass: tip error {tip_error:.2e} (limit {TIP_TOL}), fronts at the fixed end "
            f"{np.round(fronts, 4)} from exact (limit +- {FRONT_TOL})  {'ok' if ok else 'off'}", file=LOG)
      tip_axes.plot(t, tip / STRAIN, color=COLOURS[name], label=SCHEMES[name])
      reaction_axes.plot(t, reaction / FORCE, color=COLOURS[name], label=SCHEMES[name])

    tip_axes.plot(t, exact_tip(t) / STRAIN, "k--", label="reference: exact (d'Alembert)")
    tip_axes.set_xlabel("t c / L")
    tip_axes.set_ylabel("tip displacement / (L F / (E A))")
    tip_axes.set_title(f"loaded end, {mass} mass; dashed: exact")
    tip_axes.legend(fontsize=7)
    reaction_axes.plot(t, exact_reaction(t), "k--", label="reference: exact (d'Alembert)")
    reaction_axes.set_xlabel("t c / L")
    reaction_axes.set_ylabel("reaction / F")
    reaction_axes.set_title(f"fixed end, {mass} mass; dashed: exact")
    reaction_axes.legend(fontsize=7)

  # the step from the stability limit: stable up to the critical step, unstable above it
  for mass, suffix in MASSES:
    fig, cfl_axes = plt.subplots(figsize=(16 / 3, 6))
    figures.append(fig)
    for factor, run in [(0.99, f"cfl_099{suffix}"), (1., f"cfl_100{suffix}"), (1.01, f"cfl_101{suffix}")]:
      if factor == 1. and mass != "lumped":
        continue   # the exact solution is a property of the lumped mass
      rows = np.loadtxt(f"{OUT}/{run}.csv", delimiter=",", skiprows=1, ndmin=2)
      step = rows[1, 0] - rows[0, 0]
      t, tip, reaction = rows[:, 0], rows[:, 2], np.abs(rows[:, 9])
      step_ok = abs(step / (factor * CRITICAL_STEP[mass]) - 1.) <= STEP_TOL
      finished = t[-1] >= END - 2. * step
      peak = np.max(np.abs(tip)) if np.all(np.isfinite(tip)) else np.inf
      if factor < 1.:
        tip_error = relative_L2(tip, exact_tip(t))
        front_error = np.abs(front_errors(t, reaction)).max() if finished else np.inf
        ok = finished and tip_error <= TIP_TOL and front_error <= FRONT_TOL
        text = f"tip error {tip_error:.2e} (limit {TIP_TOL}), fronts {front_error:.4f} (limit {FRONT_TOL})"
      elif factor == 1.:
        tip_error = relative_L2(tip, exact_tip(t))
        ok = finished and tip_error <= EXACT_TOL
        text = f"tip error {tip_error:.2e} (limit {EXACT_TOL})"
      else:
        ok = peak > DIVERGED * 2. * STRAIN   # an early stop alone does not count
        text = f"largest tip displacement {peak / (2. * STRAIN):.3g} x the exact amplitude (unstable beyond {DIVERGED}), run to t = {t[-1]:.4g}"
      ok = ok and step_ok
      test_passed = test_passed and ok
      print(f"  LeapFrog at {factor} x critical step, {mass} mass: step {step:.6g} = {step / CRITICAL_STEP[mass]:.6f} x exact "
            f"critical step; {text}  {'ok' if ok else 'off'}", file=LOG)
      finite = np.isfinite(tip) & (np.abs(tip) < 1e3 * STRAIN)
      cfl_axes.plot(t[finite], tip[finite] / STRAIN, label=f"{factor} x critical step")
    cfl_axes.plot(np.linspace(0., END, 1000), exact_tip(np.linspace(0., END, 1000)) / STRAIN, "k--", label="reference: exact (d'Alembert)")
    cfl_axes.set_ylim(-1., 3.)
    cfl_axes.set_xlabel("t c / L")
    cfl_axes.set_ylabel("tip displacement / (L F / (E A))")
    cfl_axes.set_title(f"LeapFrog at the stability limit, {mass} mass")
    cfl_axes.legend(fontsize=7)

  # the adaptive schemes: the limit sets the step, and the run stays bounded
  fig, cap_axes = plt.subplots(figsize=(16 / 3, 6))
  figures.append(fig)
  for name, limit in LIMIT.items():
    rows = np.loadtxt(f"{OUT}/cap_{name}.csv", delimiter=",", skiprows=1, ndmin=2)
    t, tip = rows[:, 0], rows[:, 2]
    # LeapFrog's critical step is 2 / omega
    expected = CAP_FACTOR * limit * CRITICAL_STEP["consistent"] / 2.
    steps = np.diff(t)
    step_ok = steps.max() <= expected * (1. + STEP_TOL) and abs(steps[-1] / expected - 1.) <= STEP_TOL
    finished = t[-1] >= END - 0.01   # the runs end at the first step after t = 11.99
    peak = np.max(np.abs(tip)) if np.all(np.isfinite(tip)) else np.inf
    ok = step_ok and finished and peak <= DIVERGED * 2. * STRAIN
    test_passed = test_passed and ok
    print(f"  {name} with cflFactor {CAP_FACTOR}: step {steps[-1]:.6g} = {steps[-1] / expected:.6f} x expected, largest tip "
          f"displacement {peak / (2. * STRAIN):.3g} x the exact amplitude, run to t = {t[-1]:.4g}  {'ok' if ok else 'off'}", file=LOG)
    cap_axes.plot(t, tip / STRAIN, color=COLOURS[name], label=SCHEMES[name])
  cap_axes.plot(np.linspace(0., END, 1000), exact_tip(np.linspace(0., END, 1000)) / STRAIN, "k--", label="reference: exact (d'Alembert)")
  cap_axes.set_xlabel("t c / L")
  cap_axes.set_ylabel("tip displacement / (L F / (E A))")
  cap_axes.set_title(f"adaptive schemes, step limited by cflFactor {CAP_FACTOR}")
  cap_axes.legend(fontsize=7)
except Exception as e:
  print(e)
  test_passed = False

if test_passed:
  print(colored("INTEGRATOR TEST 2 PASSED", "green"))

  with PdfPages(f"{OUT}/result.pdf") as pdf:
    for i, fig in enumerate(figures):
      fig.tight_layout()
      pdf.savefig(fig)
      if i < 4:   # the figures of the runs of the schemes
        fig.savefig(f"tests/integrator2{'abcd'[i]}_result.png")
else:
  print(colored("INTEGRATOR TEST 2 FAILED", "red", attrs=["bold"]) + f" (details: {OUT}/result.log)")
  sys.exit(1)
