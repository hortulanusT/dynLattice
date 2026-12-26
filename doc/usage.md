\page usage Usage

# Example 1: spin-up of a flexible beam
As an example use-case, the transient \ref transient1 is laid out and explained.

## Explanation
Test 1 reproduces Example 5.1 from [Simo, Vu-Quoc (1988)](https://doi.org/10.1016/0045-7825(88)90073-4): a straight, initially unstressed flexible rod, clamped at one end to a rigid hub, is spun up by a prescribed base rotation. The rod is free at its other end. This serves as a first tutorial case: it involves only a single rod with a minimal (elastic) model, yet it already exercises the full dynamic solver, the rod's geometrically-exact (Cosserat) kinematics, and different boundary-conditions. The rod itself is 10m long, unloaded otherwise and starts out perfectly straight, as shown below.

![Test 1 Geometry](test1_schematic.png)

The fixed end is only fixed in translation and has a prescribed rotation \f$\psi(t)\f$ about the out-of-plane axis (`rz`). Explicit runs prescribe the acceleration: \f$\ddot\psi(t) = 6/15 \cdot (1-\cos(2\pi t/15))\f$ for \f$t<15\f$s and zero afterwards (see `model.model.disp.scaleFunc` in the detailed explanation). So the angular velocity grows smoothly to 6 rad/s and then stays constant. Physically, this drives a spin-up phase (0s-15s) in which the rod elongates under the growing centrifugal load, followed by a free-flutter phase (15s-30s) in which the tip continues to oscillate while the base rotates at constant angular velocity. The results obtained with the current implementation agree well with the reference solution from literature; see \ref transientbenchmarks for the quantitative comparison.

The settings below produce a series of ParaView (`.vtu`/`.pvd`) files that can be opened directly in ParaView, or rendered into a video like the one below:

![Test 1 Animation](test1_animate.gif)

## Setup
As a first step, we need to compile the program using `jive make`. This will create the executable `bin/dynLattice` we can use to run the simulation.

The next step is to create the needed files, starting with the geometry file, in this case `tests/transient/test1.geo`. The `GMSH` syntax can be found on their [documentation](https://gmsh.info/doc/texinfo/gmsh.html#Gmsh-scripting-language).

Now, we need to create our property file with model inputs. For our case, it can be found in `tests/transient/test1.pro` and will be explained line-by-line in the following. Note that the file contains include statements for three other input files: `input.pro`, `model.pro` and `output.pro`. Some of the contents of these included files are overwritten in `test1.pro` after the `include` statements. A detailed overview over the properties and their effects can be found in \ref prop1

# Example 2: impact on a re-entrant honeycomb lattice
The second, more involved example is `tests/transient/test4.pro`, adapted from the impact experiments in [Gärtner et al. (2025)](https://doi.org/10.1016/j.ijimpeng.2025.105402).

## Explanation
The paper studies whether re-entrant (auxetic) honeycombs help to mitigate impact loads compared to conventional lattices. The lattice here is a re-entrant honeycomb of 6×4 cells, made of elasto-plastic steel rods. For a shorter run, cells and struts are twice as large as in the experiment, which keeps the relative density. The model is a slice of the 25 mm deep specimen, as thick as the struts (1.5 mm), and all masses are scaled accordingly.

![Test 4 Geometry](test4_schematic.png)

A steel strike face lies on the lattice, and the top nodes under it are tied to it. An aluminium plunger starts 5 mm above and hits the face with \f$v_0=71\f$ m/s, with the mass and speed of the experiment. Both are rigid bodies that only move vertically and touch by contact, whose stiffness stands for that of the two bodies. The bottom edge rests on a slender elastic spring rod, which represents the finite stiffness of the base plate. The struts can touch each other as the cells collapse, so the contact between rods is enabled.

The first hit is short and elastic: the light face is thrown a few millimetres ahead, until the lattice has slowed it down and the plunger catches up. In the experiment the plunger can yield, which this elastic contact leaves out, so the real face should jump less. Both then crush the lattice to about half its height. Plastic hinges form next to the joints (bright in the animation) and the cells draw inward instead of bulging outward, which is the defining characteristic of auxetic geometries. The lattice then pushes both bodies back. The simulation ends when the plunger has left the face, with a gap of 1 mm.

![Test 4 Animation](test4_animate.gif)

There is no data in literature for exactly this setup. The test checks the balance of energy and momentum, see \ref transientbenchmarks.

## Setup
The workflow is the same as for \ref transient1 "Example 1": compile with `jive make`, then supply a geometry file (here `tests/transient/test4.geo`, which generates the honeycomb for any cell angle, aspect ratio and number of cells) and a property file (`tests/transient/test4.pro`). A detailed, line-by-line overview of the properties can be found in \ref prop2.
