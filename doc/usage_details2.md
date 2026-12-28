\page prop2 Properties for Example 2

| Command | Explanation |
| ------- | ----------- |
| **Program Control** | |
| `control.runWhile = "plunger.velo.dy < 0. \|\| 5e-3 + plunger.disp.dy - face.disp.dy < 1e-3";` | run until the plunger moves up again and is 1 mm away from the strike face (5e-3: the gap at the start) |
| **Solver Configuration** | |
| `Solver.modules = [ "integrator" ];` | defines the modules that make up the solver; again only one, called `integrator` |
| `Solver.integrator.type = "LeapFrog";` | the same integrator as in \ref prop1, with the same defaults for time step and mass matrix (\ref integratordefaults). The thin, short rods have much higher frequencies than the beam of Example 1, so the time step is much smaller. While rods are in contact, the step is shortened automatically |
| `Solver.integrator.dofs_SO3 = ["rx", "ry", "rz"];` | rotation dofs, updated with the exponential map (on SO(3)). Default: the rotation dofs of the rod model; a different list is an error |
| `Solver.integrator.updateWhen = false;` | keep the mass matrix of the first step (default: rebuilt every step, so that the rotational inertia follows the rotations); same results in 2D, faster; keep the default in 3D |
| **Input Module Configuration** | |
| `Input.modules = [ "input", "nodeInput" ];` | define the input modules: "input" for geometry reading and "nodeInput" for node group creation |
| **Geometry Input Settings** | |
| `Input.input.type = "GMSHInput";` | specify that the input module is a GMSHInputModule |
| `Input.input.verbose = false;` | suppress some outputs |
| `Input.input.store_tangents = true;` | additionally store the tangent direction of each rod segment at the nodes, needed to construct the initial (curved) rod kinematics |
| `Input.input.onelab.Rotation = "180";` | set the GMSH `onelab` parameter `Rotation` (rotates the whole structure by 180°) |
| `Input.input.onelab.BaseWidth="0.0083";` | set the honeycomb's base bar width \f$b\f$ (before scaling) |
| `Input.input.onelab.LengthRatio="0.5883253012048192";` | set the ratio between the two bar lengths of the re-entrant unit cell |
| `Input.input.onelab.Angle="55";` | set the re-entrant angle between the two bars to 55° |
| `Input.input.onelab.Thickness='0.0015';` | strut thickness, for information only: the .geo file does not use it |
| `Input.input.onelab.RepX="6";` | tile the unit cell 6 times in the horizontal (x) direction |
| `Input.input.onelab.RepY="4";` | tile the unit cell 4 times in the vertical (y) direction |
| `Input.input.onelab.Scale="2.0";` | cells twice as large as in the experiment, for a shorter run |
| `Input.input.file = "$(CASE_NAME).geo";` | set the geometry file path |
| **Node Group Definition** | |
| `Input.nodeInput.type = "PBCGroupInput";` | PBCGroupInputModule: derives the boundary node groups (`xmin`, `xmax`, `ymin`, `ymax`, and the corner nodes); there is no periodicity in this example |
| `Input.nodeInput.groupSettings.restrictToGroup = "points";` | only consider the original GMSH geometry points (not intermediate/duplicated nodes) when constructing these boundary groups |
| `Input.nodeInput.ymax.xbounds=['ORIGIN.X+SIZE.X/2-0.0327','ORIGIN.X+SIZE.X/2+0.0327'];` | narrow the group "ymax" (top edge) down to the 65.4 mm under the strike face |
| `Input.nodeInput.ymax.restrictToGroup = "beams";` | loosen the restriction for the narrowed "ymax" group to all nodes that belong to the lattice ("beams") |
| **Model Structure** | |
| `model.type = "Matrix";` | define the top-level model type as [MatrixModel](https://jive-manual.dynaflow.com/classjive_1_1model_1_1MatrixModel.html) |
| `model.model.type = "Multi";` | specify that the model contains multiple sub-models ([MultiModel](https://jive-manual.dynaflow.com/classjive_1_1model_1_1MultiModel.html)) |
| `model.model.models = [ "lattice", "impact", "fixed", "support" ];` | four sub-models: the lattice, the bodies that hit it, constraints that keep it planar, and the support |
| **Lattice / Material Configuration** | |
| `model.model.lattice.type = "Lattice";` | as in \ref prop1, use a LatticeModel to assemble many individual rods into one model |
| `model.model.lattice.prefix = "beam_";` | prefix used for the individual rod element names |
| `model.model.lattice.child.type = "specialCosseratRod";` | each rod in the lattice is again a SpecialCosseratRodModel |
| `model.model.lattice.child.dofNamesTrans = ["dx", "dy", "dz"];` | translational degrees of freedom |
| `model.model.lattice.child.dofNamesRot = ["rx", "ry", "rz"];` | rotational degrees of freedom |
| `model.model.lattice.child.material_ey = [ 0., 0., 1. ];` | set the rod's local cross-section "up" direction, needed to orient the (non-circular) rectangular cross-section: a unit vector perpendicular to the rods (the program stops if it is off by more than 2 % in length or about 1 degree) |
| `model.model.lattice.child.material.type="ElastoPlasticRod";` | unlike Test 1's purely elastic rod, use the elasto-plastic rod material to capture plastic hinge formation |
| `model.model.lattice.child.material.cross_section = "rectangle";` | rectangular cross-section |
| `model.model.lattice.child.material.side_length=[0.0015, 0.0015];` | 1.5mm × 1.5mm cross-section, also twice as large as in the experiment: the relative density stays the same |
| `model.model.lattice.child.material.young = 210e9;` | steel Young's modulus, \f$210\f$GPa |
| `model.model.lattice.child.material.poisson_ratio=0.265;` | steel Poisson's ratio |
| `model.model.lattice.child.material.density=8000.;` | steel density, \f$8000\f$ kg/m³ |
| `model.model.lattice.child.material.yieldType = "SuperEllipse";` | built-in yield surface \f$\sum_i \lvert s_i/(c_i-h_i)\rvert^{p_i}-1\f$; \f$h_i\f$ are the kinematic hardening stresses |
| `model.model.lattice.child.material.yieldStrength = [...];` | the strengths \f$c_i\f$ (one per DOF), scaled from a microscopic yield strength of 450 MPa to 280 MPa and to the cross-section |
| `model.model.lattice.child.material.yieldExponent = [...];` | the exponents \f$p_i\f$, written as floats |
| `model.model.lattice.child.material.kinematicTensor = [...];` | define the 6×6 kinematic-hardening modulus tensor, scaled from a reference hardening modulus of 20 GPa down to the 1.75 GPa hardening modulus fitted to the Johnson-Cook material model used experimentally |
| `model.model.lattice.child.material.edge_factor = 1.25;` | modify the elements at both ends of each rod (`edge_elements`, default 1) to account for the stiffening effect of the physical joints connecting the rods: their stiffness blocks (translational, coupling, rotational) are multiplied by \f$f^2\f$, \f$f^3\f$, \f$f^4\f$ and their mass blocks by \f$(2-f)^2\f$, \f$(2-f)^3\f$, \f$(2-f)^4\f$ with \f$f=1.25\f$, i.e. the edge elements become stiffer and, on purpose, lighter |
| **Self-Contact** | |
| `model.model.lattice.contact.type = "RodContact";` | enable rod-on-rod self-contact, since the re-entrant cells touch each other once sufficiently compacted |
| `model.model.lattice.contact.radius=0.00075;` | contact radius, half the side length of the struts |
| `model.model.lattice.contact.penalty=562500.;` | contact penalty stiffness in N/m |
| **Impact** | |
| `model.model.impact.type = "ImpactBC";` | ImpactModel: rigid bodies that hit the lattice, see \ref bodies |
| `model.model.impact.dof = "dy";` | the bodies only move vertically |
| `model.model.impact.radius = model.model.lattice.contact.radius;` | contact radius of the rods, as in the self-contact |
| `model.model.impact.bodies = [ "face", "plunger" ];` | two bodies: the strike face and the plunger that hits it |
| `model.model.impact.face.mass = "0.1308 / 25 * 1.5";` | mass of the steel face (130.8 g), scaled to the slice of 1.5 mm of the 25 mm deep specimen |
| `model.model.impact.face.tied = "ymax";` | the top nodes move with the face, without rotation or sideways motion |
| `model.model.impact.face.width = 0.0654;` | width of the face |
| `model.model.impact.face.offset = model.model.lattice.contact.radius;` | its lower side touches the top rods: one radius above their nodes |
| `model.model.impact.face.penalty = model.model.lattice.contact.penalty;` | the other rods cannot pass the face |
| `model.model.impact.plunger.mass = "1.199 / 25 * 1.5";` | mass of the plunger (1.199 kg), scaled in the same way |
| `model.model.impact.plunger.velocity = -71.;` | its initial velocity in m/s |
| `model.model.impact.plunger.touches = "face";` | it hits the face, not the rods |
| `model.model.impact.plunger.offset = 5e-3;` | it starts 5 mm above the face |
| `model.model.impact.plunger.penalty = 3e8;` | contact stiffness in N/m: the bodies are rigid, so the contact stands for the aluminium plunger (72 GPa, a block of 20 mm as in the FE model of the paper) and the steel face (10 mm) in series, \f$1/\sum L/(E A)\f$ |
| **Planar Constraints** | |
| `model.model.fixed.type = "Dirichlet";` | keep the whole lattice planar |
| `model.model.fixed.nodeGroups = [ "all", "all", "all", "ymin" ];` | every node, and the bottom edge |
| `model.model.fixed.dofs = [ "dz", "rx", "ry", "rz" ];` | no out-of-plane translation and rotations; the bottom edge does not rotate at all |
| `model.model.fixed.factors = [ 0., 0., 0., 0. ];` | homogeneous (zero) constraints |
| **Compliant Support Plate** | |
| `model.model.support.type = "SpringMass";` | SpringMassModel, used to model the compliant support as a small elastic rod rather than a rigid boundary |
| `model.model.support.boundary = "ymin";` | attach the spring to the bottom ("ymin") edge |
| `model.model.support.springs = [ "plate1"];` | define a single named spring, "plate1" |
| `model.model.support.plate1.extentVector = [ 0., -0.01, 0.];` | the spring rod extends 10mm further downward from the lattice's base |
| `model.model.support.plate1.nElem = 4;` | discretize the spring rod into 4 elements |
| `model.model.support.plate1.pElem = 1;` | use linear (order 1) elements for the spring rod |
| `model.model.support.plate1.type	= "specialCosseratRod";` | the spring itself is again a SpecialCosseratRodModel |
| `model.model.support.plate1.dofNamesTrans	= [ "dx", "dy", "dz" ];` | translational degrees of freedom |
| `model.model.support.plate1.dofNamesRot	= [ "rx", "ry", "rz" ];` | rotational degrees of freedom |
| `model.model.support.plate1.material_ey = [0., 0., 1.];` | cross-section orientation |
| `model.model.support.plate1.material = "ElasticRod" { ... };` | a purely elastic rod representing a steel plate, \f$0.18\f$m wide and 1.5mm deep (the slice), used to give the support a realistic, finite stiffness rather than being perfectly rigid |

\note Any other yield surface can be given as a formula with `yieldCond` instead of the three `yield...` lines above (they cannot be combined). It is interpreted and therefore slower. In the formula, `dx` to `rz` are the forces and moments and `h_dx` to `h_rz` the hardening stresses, for example
```
model.model.lattice.child.material.yieldCond = "(dz/350)^2 + (rx/0.2)^2 - 1";
```
With isotropic hardening the constant 1 of the built-in surface becomes \f$1+h_0\f$.

\note **Sub-increments of the plastic update.** The return mapping (convex cutting plane) is only first order accurate: a large strain increment in one step gives a large error. The material therefore splits a large increment into \f$n=\lceil f_\mathrm{trial}/(\mathrm{substepYield}\,|f_0|)\rceil\f$ equal sub-increments. Here \f$f_\mathrm{trial}\f$ is the value of the yield function if the whole increment were elastic, i.e. a measure of how far it overshoots the yield surface, and \f$f_0\f$ its value without stress (\f$-1\f$ in the examples above), so that the unit of the yield function does not matter. The result then hardly depends on the size of the load or time step.
- `model.model.lattice.child.material.substepYield = 0.02;` is the default (about 0.01 yield strains per sub-increment). The error is proportional to this value: a smaller value is more accurate, but slower.
- `substepYield = 0.;` switches the splitting off.
- `maxSubsteps` (default 250) limits \f$n\f$. A warning is printed once if this limit is reached.
- `precision` (default \f$10^{-5}\f$) ends the iterations of the return mapping: the yield function is then below \f$\mathrm{precision}\,|f_0|\f$.

\note **Tangent of static runs.** Static runs solve every load step with Newton's method, which needs the derivative of the stress by the strain. `model.model.lattice.child.material.tangentType` selects how it is computed. This changes the number of iterations, but not the solution (within the precision of the solver). Explicit runs do not use it. The background is explained in \ref physics.
- `"Recursive"` differentiates every iteration of the return mapping. The solver converges quadratically: a few iterations per load step. It is the default for `yieldType = "SuperEllipse"` and only available there.
- `"Numerical"` repeats the return mapping with slightly changed strains. The solver also converges quadratically in practice. It works for every yield surface and is the default for `yieldCond` with hardening.
- `"Elastic"` uses the elastic stiffness. The solver converges only linearly once the rod yields: many iterations, the more the weaker the hardening. It can still converge for very large load steps where the other two fail. It is the default without hardening: a yielding rod then has no stiffness left in the direction of the plastic flow, and with `"Numerical"` the stiffness matrix can become singular.

\section output2 Output
| Command | Explanation |
| ------- | ----------- |
| `Output.modules = [ "groupOut", "disp", "paraview" ];` | three output modules: group values, time history and ParaView |
| `Output.groupOut.type = "GroupOutput";` | GroupOutputModule, computes the values of node groups |
| `Output.groupOut.nodeGroups = [ "plunger", "face", "plate1_bot" ];` | the bodies (each is a node group) and the bottom of the support spring |
| `Output.groupOut.dofs = "dy";` | in the vertical direction |
| `Output.disp.type = "Sample";` | SampleModule, writes the time history |
| `Output.disp.file = "$(CASE_NAME)/disp.gz";` | output file (compressed text) |
| `Output.disp.separator = ",";` | comma-separated |
| `Output.disp.dataSets = [ ... ];` | the columns: time, energies, vertical momentum, displacement and velocity of plunger and face, support force and compression |
| **ParaView Visualization Output** | |
| `Output.paraview.type = "ParaView";` | ParaViewModule visualization output, as in \ref prop1 |
| `Output.paraview.groups = [ "beams","plate1" ];` | output both the lattice ("beams") and the support spring ("plate1") |
| `Output.paraview.beams.disps = ["dx", "dy", "dz"];` | translational displacement fields |
| `Output.paraview.beams.otherDofs = ["rx", "ry", "rz"];` | rotational degree of freedom fields |
| `Output.paraview.beams.el_data = [ "mat_strain", "mat_stress", "plast_strain" ];` | element data: material strain, stress, and (unlike Test 1) accumulated plastic strain |
| `Output.paraview.beams.node_data = ["fres", "F_contact", "kineticEnergy", "mass"];` | node data: residual force, contact force, kinetic energy and mass |
| `Output.paraview.beams.shape = "Line2";` | visualize the (linear) rod elements as 2-node line segments |
| `Output.paraview.plate1 = Output.paraview.beams;` | re-use the same settings for the support spring group ... |
| `Output.paraview.plate1.el_data = [ "mat_strain", "mat_stress" ];` | ... except for element data, since the spring is purely elastic (no plastic strain) |
| `Output.paraview.plate1.node_data = ["fres"];` | ... and node data, since it carries no contact or lumped mass |
| `Output.paraview.output_format = "$(CASE_NAME)/visual/step%i";` | output file naming pattern |
| `Output.paraview.sampleWhen = "t % 1e-5 < deltaTime";` | write a frame every 0.01 ms |

\section plates Flat plates

Nodes that belong to a plate, such as the loaded faces of a lattice, only move that face: the rest of the lattice can still pass through it. `PlateContact` turns such a node group into a rigid, flat plate that no rod node passes. It is a model beside the lattice, listed after it:

```
model.model.models = [ "lattice", "plateContact", "load", "fixed" ];
model.model.plateContact.type = "PlateContact";
model.model.plateContact.radius = 0.000375;       // contact radius of the rods, usually as in RodContact
model.model.plateContact.plates = [ "ymax" ];     // node groups that are plates
model.model.plateContact.ymax.dof = "dy";         // normal of the plate
model.model.plateContact.ymax.offset = 0.000375;  // surface this far beyond the group's nodes (default 0)
model.model.plateContact.ymax.penalty = 281250.;  // penalty stiffness (required)
```

- The plate is an unbounded plane, normal to `dof`, at the mean position of the group's nodes plus `offset`, away from the lattice. It moves with these nodes, however they are driven (`Dirichlet`, `ImpactBC`, `SpringMass`, added mass).
- The plates act on the rods of the element group `rods`, by default `beams`: all lines of a Gmsh mesh, whichever lattice they belong to.
- `penalty` is a number or `"auto"`, see \ref contactstiffness.
- All other rod nodes closer to the surface than the contact `radius` are pushed back with `penalty` times the overlap. The opposite force acts on the plate nodes, so it is part of `ymax.resp.dy`. There is no friction.
- The nodes of the group must lie in one plane at the start. A warning tells if other nodes already overlap with the plate then.
- It works with and without `RodContact`.
- The force acts along `dof`; with a `width` also sideways, at the edges and sides. Constrain the other degrees of freedom of the plate nodes yourself, otherwise they move freely.
- If nothing holds `dof` itself, the contact pushes the plate away. This is only intended for a free plate with its own mass. If such a plate has several nodes, they can move apart, as nothing ties them together; a warning says so.
- `width` makes the plate finite: the front of a square block of this size, centred at the group's nodes, which reaches back without end. Rods can then also touch its edges and sides.
- `touches` names a node group that the plate touches instead of the rods, without a contact radius. `tied` names one that belongs to the plate and is not checked.

\section contactstiffness Contact stiffness
The `penalty` of `RodContact`, `PlateContact` and `ImpactBC` is a stiffness in N/m: contact force = `penalty` times overlap. Give a number, or let the code choose it:

```
model.model.lattice.contact.penalty = "auto";
model.model.plateContact.ymax.penalty = "auto";
```

- `"auto"` is \f$0.75\,E^* R\f$ with the contact `radius` \f$R\f$ and \f$1/E^* = (1-\nu_1^2)/E_1 + (1-\nu_2^2)/E_2\f$. In Hertz theory (Johnson 1985, Contact Mechanics, https://doi.org/10.1017/CBO9781139171731), two crossed elastic rods have this stiffness (force / overlap) at an overlap of about \f$0.3 R\f$.
- Plates are rigid, so their term in \f$1/E^*\f$ drops out: the contact of a rod with a plate is twice as stiff as that of two equal rods.
- It needs `young` and `poisson_ratio` (or `shear_modulus`) in the material of the lattice, and the contact `radius`. Two rigid bodies that touch each other (`touches`) have no radius: give a number there.
- It is an elastic estimate: rods that yield where they touch are softer.
- A higher penalty means less overlap, but shorter time steps while contacts are closed.

\section twistwarning Warning about twisted elements
A warning names the first element of a rod whose two nodes are rotated by more than 170 degrees against each other, and the end of the run repeats how many there were. At 180 degrees the rotation between the nodes is no longer unique, and the energy of the element jumps. This happens in very fast impacts and in strongly folded rods; use more elements per rod, and do not trust the results after that time without checking the energy.

\section bodies Rigid bodies that hit a lattice
`ImpactBC` creates rigid bodies. Each is one node with a mass and an initial velocity that moves along one dof. It stands after the lattice in the model list:

```
model.model.impact.type = "ImpactBC";
model.model.impact.dof = "dy";
model.model.impact.radius = 0.000375;         // contact radius of the rods
model.model.impact.bodies = [ "striker" ];
model.model.impact.striker.mass = 0.036;
model.model.impact.striker.velocity = -71.;   // default 0
model.model.impact.striker.position = 0.07;   // of its surface along dof
model.model.impact.striker.penalty = 281250.;
```

- The name of a body is also a node group, for example for `GroupOutput`: `striker.disp.dy`.
- A body with a `penalty` is a plate as in \ref plates and takes the settings `offset`, `width` and `touches`. `rods` is given once for all bodies, next to `radius`. A body without a `penalty` touches nothing.
- `tied` names a node group that is fixed to the body: it moves with it along `dof` and is held at zero in all other degrees of freedom. Do not prescribe other values for these nodes elsewhere.
- Without `position` the body starts at the nodes tied to it, or at those it touches.
- The time step takes the masses and the contact into account.
- The old input with `nodeGroups`, `dofs` and `weights` still works, with a warning. It applies the force of the previous step, and the time step does not know the mass.
