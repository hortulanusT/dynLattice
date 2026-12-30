#!/usr/bin/python3

# Undeformed geometry/BC schematic for transient test 4 (impact on a re-entrant honeycomb).
# Needs the ParaView frames of the test (PARAVIEW=1): the mesh is too intricate to sketch by hand.
import sys
from pathlib import Path

import numpy as np
from matplotlib import pyplot as plt
from matplotlib.collections import LineCollection
from matplotlib.patches import FancyArrowPatch, Rectangle

sys.path.insert(0, str(Path(__file__).parent))
from _vtu import read_pieces, read_pvd

CASE_DIR = Path(__file__).parent / "test4"
FACE = (0.0654, 0.01)  # width and height
PLUNGER_HEIGHT = 0.012  # only its lower end
SUPPORT_WIDTH = 0.18

beams, support = read_pieces(read_pvd(CASE_DIR / "visual/step.pvd")[0][1])
x_min, y_min = beams["points"][:, :2].min(axis=0)
x_max, y_max = beams["points"][:, :2].max(axis=0)
middle = 0.5 * (x_min + x_max)
height = np.ptp(support["points"][:, 1])
gap = 0.005  # between plunger and face at the start

fig, ax = plt.subplots(figsize=(6, 4.5))
ax.add_collection(LineCollection(beams["points"][beams["lines"]][:, :, :2], colors="tab:blue", linewidths=1))
ax.add_patch(Rectangle((middle - FACE[0] / 2, y_max), *FACE, color="tab:gray"))
ax.add_patch(Rectangle((middle - FACE[0] / 2, y_max + FACE[1] + gap), FACE[0], PLUNGER_HEIGHT, color="0.3"))
ax.add_patch(Rectangle((middle - SUPPORT_WIDTH / 2, y_min - height), SUPPORT_WIDTH, height, color="0.8"))

side = middle + FACE[0] / 2 + 0.004
ax.annotate("strike face, tied to the lattice", (side, y_max + FACE[1] / 2), va="center", fontsize=9)
ax.annotate("plunger", (side, y_max + FACE[1] + gap + PLUNGER_HEIGHT / 2), va="center", fontsize=9)
ax.annotate("base plate, modelled as a spring", (middle, y_min - height / 2), ha="center", va="center", fontsize=9)
ax.add_patch(FancyArrowPatch((middle, y_max + 0.045), (middle, y_max + 0.029), arrowstyle="-|>", mutation_scale=18,
                             color="k"))
ax.annotate(r"$v_0 = 71$ m/s", (middle + 0.004, y_max + 0.039), va="center", fontsize=10)

ax.set_xlim(middle - SUPPORT_WIDTH / 2, middle + SUPPORT_WIDTH / 2)
ax.set_ylim(y_min - height - 0.002, y_max + 0.047)
ax.set_aspect("equal")
ax.axis("off")
fig.tight_layout()
fig.savefig(CASE_DIR.parent / "test4_schematic.png", dpi=150)
