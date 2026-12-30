///////////////////////////////////
///// RIGID STRIKER ON A ROD //////
///////////////////////////////////

// An elastic rod, clamped at the bottom, is hit from above by a rigid striker with the mass of the rod. Until the wave in
// the rod returns from the clamp (2 L / c = 0.02), the rod resists with E A / c times the velocity of its tip, so the
// striker slows down as exp(-t / 0.01).

// PROGRAM_CONTROL
control.runWhile = "t < 0.05";

// SOLVER
Solver.modules = [ "integrator" ];
Solver.integrator.type = "LeapFrog";
Solver.integrator.cflFactor = 0.2;
Solver.integrator.dofs_SO3 = [ "rx", "ry", "rz" ];
Solver.integrator.updateWhen = false;

// INPUT
Input.modules = [ "input", "groupInput" ];
Input.input.type = "GMSHInput";
Input.input.file = "$(CASE_NAME).geo";
Input.groupInput.type = "GroupInput";
Input.groupInput.nodeGroups = [ "bottom", "tip" ];
Input.groupInput.bottom.ytype = "min";
Input.groupInput.tip.ytype = "max";

// ACTUAL_MODEL
model.type = "Matrix";
model.model.type = "Multi";
model.model.models = [ "lattice", "impact", "clamp" ];
model.model.lattice.type = "Lattice";
model.model.lattice.prefix = "beam_";
model.model.lattice.child.type = "specialCosseratRod";
model.model.lattice.child.dofNamesTrans = [ "dx", "dy", "dz" ];
model.model.lattice.child.dofNamesRot = [ "rx", "ry", "rz" ];
model.model.lattice.child.material.type = "ElasticRod";
model.model.lattice.child.material.cross_section = "circle";
model.model.lattice.child.material.radius = 0.02;
model.model.lattice.child.material.young = 1e4;
model.model.lattice.child.material.poisson_ratio = 0.3;
model.model.lattice.child.material.density = 1.;

// the striker starts in touch with the tip: its surface one contact radius above it
model.model.impact.type = "ImpactBC";
model.model.impact.dof = "dy";
model.model.impact.radius = 0.02;
model.model.impact.bodies = [ "striker" ];
model.model.impact.striker.mass = "PI * 0.02^2";
model.model.impact.striker.velocity = -0.1;
model.model.impact.striker.position = 0.02;
model.model.impact.striker.penalty = 1e5;

model.model.clamp.type = "Dirichlet";
model.model.clamp.nodeGroups = [ "bottom", "bottom", "bottom", "bottom", "bottom", "bottom" ];
model.model.clamp.dofs = [ "dx", "dy", "dz", "rx", "ry", "rz" ];
model.model.clamp.factors = [ 0., 0., 0., 0., 0., 0. ];

// OUTPUTS
Output.modules = [ "bodies", "disp", "resp", "paraview" ];
Output.bodies.type = "GroupOutput";
Output.bodies.nodeGroups = [ "striker", "bottom" ];
Output.bodies.dofs = "dy";
Output.disp.type = "Sample";
Output.disp.file = "$(CASE_NAME)/disp.csv";
Output.disp.separator = ",";
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "striker.velo.dy" ];
Output.resp.type = "Sample";
Output.resp.file = "$(CASE_NAME)/resp.csv";
Output.resp.separator = ",";
Output.resp.dataSets = [ "t", "bottom.resp.dy" ];
Output.paraview.type = "ParaView";
Output.paraview.output_format = "$(CASE_NAME)/visual/step%d";
Output.paraview.sampleWhen = "t % 0.0005 < deltaTime";
Output.paraview.groups = [ "beams" ];
Output.paraview.beams.shape = "Line2";
Output.paraview.beams.disps = model.model.lattice.child.dofNamesTrans;
Output.paraview.beams.otherDofs = model.model.lattice.child.dofNamesRot;
Output.paraview.beams.node_data = [ "fint", "fext", "fres" ];
Output.paraview.beams.el_data = [ "strain", "stress" ];

// LOGGING
log.pattern = "*.warn | *.info";
log.file = "-";
