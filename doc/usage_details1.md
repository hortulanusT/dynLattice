\page prop1 Properties for Example 1

| Command | Explanation |
| ------- | ----------- |
| **Program Control** | |
| `control.runWhile = "t <= 30";` | lets the control module (cf. main.cpp) terminate the simulation once the variable `t` (defaults to the current simulation time in seconds) has become greater than `30`. |
| **Solver Configuration** | |
| `Solver.modules = [ "integrator" ];` | defines the modules, that make up the solver. In our case it is only one, called `integrator`. |
| `Solver.integrator.type = "LeapFrog";` | use the explicit central difference (velocity Verlet) integrator, LeapFrogModule (the name must match the one declared in the [ModuleFactory](https://jive-manual.dynaflow.com/classjive_1_1app_1_1ModuleFactory.html)). It chooses a stable time step itself, see \ref integratordefaults |
| `Solver.integrator.dofs_SO3 = [ "rx", "ry", "rz" ];` | rotation dofs, updated with the exponential map (on SO(3)). Default: the rotation dofs of the rod model; a different list is an error |
| `Solver.integrator.updateWhen = false;` | keep the mass matrix of the first step (default: rebuilt every step, so that the rotational inertia follows the rotations); same results in 2D, faster; keep the default in 3D |
| **Material Properties** | |
| `params.rod_details.material.type = "ElasticRod";` | define the type of the material to be ElasticRodMaterial |
| `params.rod_details.material.cross_section = "square";` | define the rod to be of square cross-section |
| `params.rod_details.material.side_length = "sqrt(12/2e3)";` | define the sides to be \f$\sqrt{12/2e3}\approx0.0775\f$ (meter) long |
| `params.rod_details.material.young = "5.6e10/12";` | define the rods Young's modulus to be \f$5.6e10/12\approx4.67e9\f$ (Pascal) |
| `params.rod_details.material.shear_modulus = 2e9;` | define the rods shear modulus to be \f$2e9\f$ (Pascal) |
| `params.rod_details.material.density = 200.;` | define the rod to have a density of \f$200\f$ (kilogram/meter³) |
| **File Includes** | |
| `include "input.pro";` | include the \ref input file defining input modules and geometry reading |
| `include "model.pro";` | include the \ref model file defining the physical model |
| `include "output.pro";` | include the \ref output file defining output modules and data collection |
| **Additional Settings** | |
| `Input.input.order = 2;` | set the interpolation order for the input elements to 2 (quadratic elements) |
| **Force Model Override** | |
| `model.model.force.type = "None";` | override the force model from model.pro to have no applied forces |
| **Displacement Boundary Conditions** | |
| `model.model.disp.type = "LoadScale";` | set the displacement boundary condition to use load scaling ([LoadScaleModel](https://jive-manual.dynaflow.com/classjive_1_1model_1_1LoadScaleModel.html)) (in dynamic simulations prescribed displacements are applied as accelerations) |
| `model.model.disp.scaleFunc = "if (t<15, 6/15 * (1 - cos(2*PI/15 * t)), 0)";` | define a time-dependent scaling function: the angular acceleration in rad/s², one full cosine wave from zero to zero during the first 15s, then zero |
| `model.model.disp.model.type = "Dirichlet";` | specify that the displacement model uses Dirichlet boundary conditions (DirichletModel) (they will apply to the acceleration in the dynamic solves) |
| `model.model.disp.model.nodeGroups = [ "fixed" ];` | apply the displacement (acceleration) boundary condition to the "fixed" node group |
| `model.model.disp.model.factors = [ 1. ];` | set the scaling factor for the displacement (acceleration) to 1.0 |
| `model.model.disp.model.dofs = [ "rz" ];` | apply the displacement (acceleration) boundary condition to the rz (rotation about z-axis) degree of freedom |
| **CSV Output Configuration** | |
| `Output.disp.type = "Sample";` | override the output type from output.pro to use sampling output ([SampleModule](https://jive-manual.dynaflow.com/classjive_1_1app_1_1SampleModule.html)) |
| `Output.disp.file = "$(CASE_NAME)/disp.gz";` | specify the output file path using the case name variable, compressed with gzip |
| `Output.disp.dataSets = [ "free.disp.dx", "free.disp.dy", "free.disp.dz", "free.disp.rx", "free.disp.ry", "free.disp.rz" ];` | define the datasets to output: all displacement and rotation components for the "free" node group |
| `Output.disp.dataSets += "fixed.disp.rz";` | append the rz displacement of the "fixed" node group to the output datasets |
| `Output.disp.dataSets += "t";` | append the time variable to the output datasets |
| `Output.disp.separator = ",";` | set the CSV separator character to comma |
| **ParaView Visualization Output** | |
| `Output.modules += "paraview";` | add a ParaView output module to the existing output modules |
| `Output.paraview.type = "ParaView";` | specify the module type as ParaViewModule visualization output |
| `Output.paraview.output_format = "$(CASE_NAME)/visual/step%i";` | set the output format with case name and step numbering |
| `Output.paraview.groups = [ "beams" ];` | define the groups to include in ParaView output (beams) |
| `Output.paraview.beams.shape = "Line3";` | visualize the (quadratic) rod elements as 3-node line segments |
| `Output.paraview.beams.disps = model.model.rodMesh.child.dofNamesTrans;` | include translational displacement fields in the ParaView output |
| `Output.paraview.beams.otherDofs = model.model.rodMesh.child.dofNamesRot;` | include rotational degree of freedom fields in the ParaView output |
| `Output.paraview.beams.node_data = ["fint", "fext", "fres"];` | specify node data to output: internal forces, external forces, and residual forces |
| `Output.paraview.beams.el_data = ["strain", "stress", "mat_stress", "mat_strain"];` | specify element data to output: strain, stress, material stress, and material strain |
| `Output.paraview.sampleWhen = "t % 0.1 < deltaTime";` | set the sampling condition: output when time modulo 0.1 is less than the time step size (every 0.1 seconds) |


\section integratordefaults Time step and mass matrix
The input above relies on the defaults of the explicit integrators. This section explains them and how to change them.

**Time step.** `LeapFrog` uses a time step of 0.9 times the critical time step \f$\Delta t_\mathrm{crit} = 2/\omega_\mathrm{max}\f$, where \f$\omega_\mathrm{max}\f$ is the highest natural frequency of any single rod element. Both values are written to the log if it records info messages (`log.pattern = "*.info";`).

The step is constant as long as nothing touches. Closed contacts make the system stiffer, so the step becomes shorter:

- \f$\omega_\mathrm{max}^2\f$ is replaced by \f$\omega_\mathrm{max}^2 + \omega_\mathrm{contact}^2\f$, where \f$\omega_\mathrm{contact}^2\f$ is the largest ratio of contact stiffness to mass of a node.
- The step is at most \f$0.4 \cdot 2/\omega_\mathrm{contact}\f$: about four steps per hit. With fewer steps a stiff contact would create energy.
- If a stiff contact closes during a step, this step is repeated with the shorter length.
- Afterwards the step grows back by at most 5 % per step.

To change the time step:

- For another fraction of the critical step, set e.g. `Solver.integrator.cflFactor = 0.5;`.
- To give the time step in seconds, set e.g. `Solver.integrator.deltaTime = 1e-5;` and no `cflFactor`. This step stays constant, also with contact. A step above the critical one is unstable and causes a warning.

Two things to watch in runs with contact:

- `loadIncr` and `dispIncr` add a fixed amount every time step, not per second. Since contact shortens the step, a load or displacement ramped this way grows faster while rods touch.
- `minDTime` also holds in contact. If a contact needs a shorter step than that, the run can become unstable; a warning says so the first time. Keep `minDTime` well below the free time step or leave it out.

An explicit run stops with an error if it has diverged, i.e. if a displacement is not finite or larger than \f$10^6\f$ times the size of the model. An adaptive run also stops if the error of a step is not a number, because the step was much too large.

**Adaptive integrators.** `"MilneDevice"` and `"EmbeddedRK"` (with `kind = "ode23"` or `"ode45"`) adjust the time step during the run, starting from `deltaTime`, so that the estimated error stays below `precision`. Displacement errors are measured relative to `lengthScale` (default \f$10^{-3}\f$ m); rotation errors are first converted into displacements with the length `rotationScale` (default: equal to `lengthScale`). The time step also stays at or below `cflFactor` times the stability limit of the scheme, contact included.

**Mass matrix.** By default the translational mass is *lumped*: each node gets its share of the mass of the adjacent elements, so that the accelerations can be computed node by node, which is fast. `Solver.integrator.mass = "consistent";` uses the consistent mass matrix instead. Short waves travel slower than the exact wave speed with the lumped mass, and faster with the consistent mass; the difference vanishes as the mesh is refined.

**Damping.** There is no damping by default. It can be switched on for the rods and for the contact between them, and acts in explicit runs only:

- `model.model.rodMesh.child.material.dampingTime = 1e-8;` adds the stress \f$\tau\,\mathbf{C}\,\dot{\mathbf{E}}\f$ to all six section forces (Kelvin-Voigt damping, [Linn et al. (2013)](https://doi.org/10.5194/ms-4-79-2013)), with the elastic stiffness \f$\mathbf{C}\f$, the strain rate \f$\dot{\mathbf{E}}\f$ and the damping time \f$\tau\f$ in seconds. A vibration with the frequency \f$\omega\f$ gets \f$\omega\tau/2\f$ of critical damping.
- `model.model.rodMesh.child.material.bulkViscosity = 0.06;` adds \f$0.06\,l/c\f$ to \f$\tau\f$ (element length \f$l\f$, axial wave speed \f$c\f$). This smooths the numerical ringing of the mesh and vanishes as the mesh is refined. The value is the fraction of critical damping in the highest axial mode of an element.
- `model.model.lattice.contact.damping = 0.05;` adds a dashpot to `RodContact`, as a fraction of critical damping for the (lumped) masses of the nodes in contact, from 0 to 0.15. The contact never pulls. Where two nodes inside rods meet, four element pairs share the contact and the damping is twice the input. The limit of 0.15 keeps the time step stable there, with the lumped mass and a `bulkViscosity` up to 0.06; stay below 0.07 with the consistent mass.

The viscous stress acts on top of the yield stress, also while a rod yields, so large values make a plastic rod too strong. Damping shortens the time step. The energy lost is in `viscousEnergy` (rods and contact) and `contactDissipation` (the contact part of it), not in `dissipatedEnergy`. The stress output does not contain the viscous stress, but the nodal forces do; with `LeapFrog` they contain it for the velocity in the middle of the step, which the scheme uses, instead of the one at its end.

\note With the lumped mass every node needs mass. A node that belongs to no rod element (e.g. the centre point of a gmsh `Circle`) must have all its degrees of freedom constrained, otherwise the run stops with an error.

\section input input.pro
The `input.pro` file defines the input modules responsible for reading geometry and defining node groups. Here are the line-by-line explanations:

| Command | Explanation |
| ------- | ----------- |
| **Input Module Configuration** | |
| `Input.modules = [ "input", "groupInput" ];` | define the input modules: "input" for geometry reading and "groupInput" for node group creation |
| **Geometry Input Settings** | |
| `Input.input.type = "GMSHInput";` | specify that the input module is a GMSHInputModule |
| `Input.input.file = "$(CASE_NAME).geo";` | set the geometry file path using the case name variable with .geo extension |
| **Node Group Definition** | |
| `Input.groupInput.type = "GroupInput";` | specify that the groupInput module is a GroupInputModule |
| `Input.groupInput.nodeGroups = [ "fixed", "free" ];` | define two node groups: "fixed" and "free" |
| **Fixed Group Criteria** | |
| `Input.groupInput.fixed.xtype = "min";` | nodes in "fixed" group have minimum x-coordinate values |
| `Input.groupInput.fixed.ytype = "min";` | nodes in "fixed" group have minimum y-coordinate values |
| `Input.groupInput.fixed.ztype = "min";` | nodes in "fixed" group have minimum z-coordinate values |
| **Free Group Criteria** | |
| `Input.groupInput.free.xtype = "max";` | nodes in "free" group have maximum x-coordinate values |
| `Input.groupInput.free.ytype = "max";` | nodes in "free" group have maximum y-coordinate values |
| `Input.groupInput.free.ztype = "max";` | nodes in "free" group have maximum z-coordinate values |

\section model model.pro
The `model.pro` file defines the physical model and boundary conditions. Here are the line-by-line explanations:

| Command | Explanation |
| ------- | ----------- |
| **Model Structure** | |
| `model.type = "Matrix";` | define the top-level model type as [MatrixModel](https://jive-manual.dynaflow.com/classjive_1_1model_1_1MatrixModel.html) |
| `model.model.type = "Multi";` | specify that the model contains multiple sub-models ([MultiModel](https://jive-manual.dynaflow.com/classjive_1_1model_1_1MultiModel.html)) |
| `model.model.models = [ "rodMesh", "fixed", "force", "disp" ];` | define the four sub-models: rod mesh, fixed boundaries, forces, and displacements |
| **Rod Mesh Configuration** | |
| `model.model.rodMesh.type = "Lattice";` | specify the rod mesh as a LatticeModel (for beam/rod networks) |
| `model.model.rodMesh.prefix = "beam_";` | set the prefix for beam element names to "beam_" |
| `model.model.rodMesh.child.type = "specialCosseratRod";` | define individual rod elements as SpecialCosseratRodModel |
| `model.model.rodMesh.child.dofNamesTrans = ["dx", "dy", "dz"];` | define translational degrees of freedom: x, y, z displacements |
| `model.model.rodMesh.child.dofNamesRot = ["rx", "ry", "rz"];` | define rotational degrees of freedom: rotations about x, y, z axes |
| `model.model.rodMesh.child += params.rod_details;` | inherit additional rod properties from the params.rod_details defined in main file |
| **Fixed Boundary Conditions** | |
| `model.model.fixed.type = "Dirichlet";` | specify the fixed boundary conditions to use the DirichletModel |
| `model.model.fixed.maxDisp = 0.;` | set maximum displacement limit to 0 (fully constrained) |
| `model.model.fixed.dispIncr = 0.;` | set displacement increment to 0 (no movement allowed) |
| `model.model.fixed.nodeGroups = [ "fixed", "fixed", "fixed" ];` | apply constraints to "fixed" node group for all three translational DOFs |
| `model.model.fixed.dofs = model.model.rodMesh.child.dofNamesTrans;` | constrain all translational degrees of freedom (dx, dy, dz) |
| `model.model.fixed.factors = [ 0., 0., 0. ];` | set constraint factors to 0 for all translational DOFs (no movement) |
| `model.model.fixed.nodeGroups += [ "fixed", "fixed", "fixed" ];` | extend constraints to rotational DOFs for the same node group |
| `model.model.fixed.dofs += model.model.rodMesh.child.dofNamesRot;` | add rotational degrees of freedom (rx, ry, rz) to constraints |
| `model.model.fixed.factors += [ 0., 0., 0. ];` | set constraint factors to 0 for all rotational DOFs (no rotation) |
| **Force Boundary Conditions** | |
| `model.model.force.type = "Neumann";` | specify the force boundary conditions to use the NeumannModel |
| `model.model.force.initLoad = 0.;` | set initial load value to 0 |
| `model.model.force.loadIncr = 0.;` | set load increment to 0 (no force applied by default) |
| `model.model.force.nodeGroups = [ "fixed" ];` | apply force boundary condition to "fixed" node group |
| `model.model.force.factors = [ 0. ];` | set force scaling factor to 0 (no force applied) |
| `model.model.force.dofs = [ "dx" ];` | specify that force is applied in x-direction |
| **Displacement Boundary Conditions** | |
| `model.model.disp.type = "Dirichlet";` | specify the prescribed displacements to use the DirichletModel |
| `model.model.disp.initDisp = 0.;` | set initial displacement to 0 |
| `model.model.disp.dispIncr = 0.;` | set displacement increment to 0 (no prescribed displacement by default) |
| `model.model.disp.nodeGroups = [ "fixed" ];` | apply displacement boundary condition to "fixed" node group |
| `model.model.disp.factors = [ 0. ];` | set displacement scaling factor to 0 (no prescribed displacement) |
| `model.model.disp.dofs = [ "dx" ];` | specify that displacement is prescribed in x-direction |

\section output output.pro
The `output.pro` file defines the output modules for data collection and logging. Here are the line-by-line explanations:

| Command | Explanation |
| ------- | ----------- |
| **Output Module Configuration** | |
| `Output.modules = [ "loadextent", "disp" ];` | define two output modules: "loadextent" for force tracking and "disp" for displacement data |
| **Load Extent Output** | |
| `Output.loadextent.type = "GroupOutput";` | use the GroupOutputModule to extract data from the output groups |
| `Output.loadextent.nodeGroups = [ "fixed", "free" ];` | track data for both "fixed" and "free" node groups |
| `Output.loadextent.dofs = model.model.rodMesh.child.dofNamesTrans;` | include translational degrees of freedom (dx, dy, dz) in output |
| `Output.loadextent.dofs += model.model.rodMesh.child.dofNamesRot;` | add rotational degrees of freedom (rx, ry, rz) to output |
| `Output.loadextent.dimensions = model.model.rodMesh.child.dofNamesTrans;` | specify spatial dimensions for output based on translational DOFs |
| **Displacement CSV Output** | |
| `Output.disp.type = "CSVOutput";` | use the CSVOutputModule to output the collected data |
| `Output.disp.file = "$(CASE_NAME)/disp.gz";` | set output file path with case name and gzip compression |
| `Output.disp.vectors = [ "state = disp" ];` | output displacement state vectors |
| **Logging Configuration** | |
| `log.pattern = "*.warn";` | log only warnings (`"*.info"`: information such as the time step, `"*"`: everything) |
| `log.file = "-";` | direct log output to standard output (console) using "-" |
