#!/usr/bin/python3

# TEST 7: convergence rate of the global Newton-Raphson solver while the rod yields. Quadratic convergence: every residual
# is at most a constant times the square of the one before.
import re
import sys

import numpy as np
from matplotlib import pyplot as plt
from termcolor import colored

STEPS = 10             # load steps, as in tests/plastic/test7.pro
PRECISION = 1e-9       # of the solver, as in tests/plastic/test7.pro; residuals below it are close to round-off
# residual over the square of the one before, in the last load step: the rod yields already at its start. While yielding
# begins (load step 9) the set of yielding points changes between the iterations, and the rate says less.
RATE_LIMIT = 10.

# details of the checks; on screen only PASSED, FAILED or RUN THROUGH
LOG = open("tests/plastic/test7/result.log", "w")

test_passed = False

try:
  # scaled residuals of every load step
  steps = []
  with open("tests/plastic/test7/run.log") as run_log:
    for iteration, residual in re.findall(r"iter = (\d+), scaled residual = (\S+)", run_log.read()):
      if int(iteration) == 1:
        steps.append([])
      steps[-1].append(float(residual))
  if len(steps) != STEPS:
    raise RuntimeError(f"{len(steps)} load steps in the log, expected {STEPS}: see tests/plastic/test7.pro")

  for i, residuals in enumerate(steps):
    print(f"  load step {i + 1}: residuals", " ".join(f"{r:.1e}" for r in residuals), file=LOG)

  last = np.array(steps[-1])
  before, after = last[:-1], last[1:]
  used = after > PRECISION
  rate = after[used] / before[used]**2
  converged = last[-1] <= PRECISION
  print("  last load step, residual over the square of the one before:", " ".join(f"{r:.2g}" for r in rate),
        f"(limit {RATE_LIMIT:.0f})", file=LOG)

  plt.figure(figsize=(16 / 3, 6))
  plt.loglog(steps[-2][:-1], steps[-2][1:], "o-", ms=4, color="lightgray", label="load step before, yielding begins: not judged")
  plt.loglog(before, after, "o-", ms=4, label="simulation, last load step")
  line = np.logspace(-5, 0, 50)
  plt.loglog(line, RATE_LIMIT * line**2, "k--", label=f"limit: {RATE_LIMIT:.0f} times the square of the residual before")
  plt.axhline(PRECISION, color="gray", lw=0.8, ls=":", label="precision of the solver: not judged below")
  plt.xlabel("scaled residual of an iteration")
  plt.ylabel("scaled residual of the next iteration")
  plt.title("convergence of the Newton-Raphson solver, plastic")
  plt.legend(fontsize=7)

  test_passed = bool(converged and len(rate) >= 3 and rate.max() <= RATE_LIMIT)
except Exception as e:
  print(e)

if test_passed:
  print(colored("PLASTIC TEST 7 PASSED", "green"))

  plt.tight_layout()
  plt.savefig("tests/plastic/test7/result.pdf")
  plt.savefig("tests/plastic7_result.png")
else:
  print(colored("PLASTIC TEST 7 FAILED", "red", attrs=["bold"]) + " (details: tests/plastic/test7/result.log)")
  sys.exit(1)
