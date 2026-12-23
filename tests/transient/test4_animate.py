#!/usr/bin/python3

# Renders the ParaView frames of transient test 4 (PARAVIEW=1) into a GIF for the docs.
import sys
from pathlib import Path

import numpy as np
import matplotlib.animation as animation
from matplotlib import pyplot as plt
from matplotlib.collections import LineCollection
from matplotlib.patches import Rectangle

sys.path.insert(0, str(Path(__file__).parent))
from _vtu import read_pieces, read_pvd

CASE_DIR = Path(__file__).parent / "test4"
FACE = (0.0654, 0.01)  # width and height
START_GAP = 0.005  # between plunger and face

frames = read_pvd(CASE_DIR / "visual/step.pvd")
data = np.loadtxt(CASE_DIR / "disp.gz", delimiter=",")  # columns: see test4.pro

beams, _ = read_pieces(frames[0][1])
x_min, y_min = beams["points"][:, :2].min(axis=0)
x_max, y_max = beams["points"][:, :2].max(axis=0)
left = 0.5 * (x_min + x_max - FACE[0])
strain_max = np.linalg.norm(read_pieces(frames[-1][1])[0]["cell_data"]["plast_strain"], axis=1).max()

fig, ax = plt.subplots(figsize=(5, 4))
writer = animation.PillowWriter(fps=15)

with writer.saving(fig, str(CASE_DIR.parent / "test4_animate.gif"), dpi=120):
  for time, path in frames:
    beams, _ = read_pieces(path)
    points = (beams["points"] + beams["point_data"]["Displacement"])[:, :2]
    plunger = y_max + FACE[1] + START_GAP + np.interp(time, data[:, 0], data[:, 5])
    face = y_max + np.interp(time, data[:, 0], data[:, 7])

    ax.clear()
    ax.add_patch(Rectangle((left, plunger), FACE[0], 0.1, color="0.3"))
    ax.add_patch(Rectangle((left, face), *FACE, color="tab:gray"))
    ax.axhline(y_min, color="0.8", lw=3)
    # colour: plastic strain, shows the plastic hinges
    ax.add_collection(LineCollection(points[beams["lines"]], cmap="viridis", linewidths=1.5, clim=(0., 0.5 * strain_max),
                                     array=np.linalg.norm(beams["cell_data"]["plast_strain"], axis=1)))
    ax.set_xlim(x_min - 0.01, x_max + 0.01)
    ax.set_ylim(y_min - 0.01, y_max + 0.03)
    ax.set_aspect("equal")
    ax.set_title(f"t = {time * 1e3:4.2f} ms")
    ax.set_xlabel("x (m)")
    ax.set_ylabel("y (m)")
    fig.tight_layout()
    writer.grab_frame()
