///////////////////////////////////
///// RIGID PLUNGER ON A FACE /////
///////////////////////////////////

// A rigid plunger hits a rigid face, which is tied to the tip of the rod of test 4a and three times lighter: an elastic
// collision. The plunger keeps half of its velocity and flies freely. The face starts with 1.5 times the velocity of the
// plunger and slows down as the striker in test 4a, until the wave returns from the clamp.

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

model.model.impact.type = "ImpactBC";
model.model.impact.dof = "dy";
model.model.impact.radius = 0.02;
model.model.impact.bodies = [ "face", "plunger" ];
model.model.impact.face.mass = "PI * 0.02^2";
model.model.impact.face.tied = "tip";
model.model.impact.plunger.mass = "3 * PI * 0.02^2";
model.model.impact.plunger.velocity = -0.1;
model.model.impact.plunger.touches = "face";
model.model.impact.plunger.penalty = 1e6;

model.model.clamp.type = "Dirichlet";
model.model.clamp.nodeGroups = [ "bottom", "bottom", "bottom", "bottom", "bottom", "bottom" ];
model.model.clamp.dofs = [ "dx", "dy", "dz", "rx", "ry", "rz" ];
model.model.clamp.factors = [ 0., 0., 0., 0., 0., 0. ];

// OUTPUTS
Output.modules = [ "bodies", "disp", "resp", "paraview" ];
Output.bodies.type = "GroupOutput";
Output.bodies.nodeGroups = [ "face", "plunger", "bottom" ];
Output.bodies.dofs = "dy";
Output.disp.type = "Sample";
Output.disp.file = "$(CASE_NAME)/disp.csv";
Output.disp.separator = ",";
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "face.velo.dy", "plunger.velo.dy", "face.disp.dy", "plunger.disp.dy" ];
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
