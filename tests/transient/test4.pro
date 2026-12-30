///////////////////////////////////
//// IMPACT ON A RE-ENTRANT GRID //
///////////////////////////////////

// Impact experiment of Gaertner et al. (2025), 10.1016/j.ijimpeng.2025.105402: a plunger hits the steel strike face on top
// of a re-entrant honeycomb. Cells and struts are twice as large as in the experiment (Scale = 2,
// struts of 1.5 instead of 0.75 mm), so the relative density is the same. The model is a slice of 1.5 mm (the thickness of
// the struts) of the 25 mm deep specimen, so all masses are scaled by 1.5 / 25.

// PROGRAM_CONTROL
// until the plunger has bounced off and is 1 mm away from the face
control.runWhile = "plunger.velo.dy < 0. || 5e-3 + plunger.disp.dy - face.disp.dy < 1e-3"; // 5e-3: gap at the start

// SOLVER
Solver.modules = [ "integrator" ];
Solver.integrator.type = "LeapFrog";
Solver.integrator.dofs_SO3 = ["rx", "ry", "rz"];
Solver.integrator.updateWhen = false;

// INPUT
Input.modules = [ "input", "nodeInput" ];

Input.input.type = "GMSHInput";
Input.input.verbose = false;
Input.input.store_tangents = true;
Input.input.onelab.Rotation = "180";
Input.input.onelab.BaseWidth='0.0083';
Input.input.onelab.LengthRatio='0.5883253012048192';
Input.input.onelab.Angle='55';
Input.input.onelab.Thickness='0.0015';
Input.input.onelab.RepX='6';
Input.input.onelab.RepY='4';
Input.input.onelab.Scale='2.0';
Input.input.file = "$(CASE_NAME).geo";

Input.nodeInput.type = "PBCGroupInput";
Input.nodeInput.groupSettings.restrictToGroup = "points";
// the top nodes under the strike face, 65.4 mm wide
Input.nodeInput.ymax.xbounds=['ORIGIN.X+SIZE.X/2-0.0327','ORIGIN.X+SIZE.X/2+0.0327'];
Input.nodeInput.ymax.restrictToGroup = "beams";

// ACTUAL_MODEL
model.type = "Matrix";
model.model.type = "Multi";
model.model.models = [ "lattice", "impact", "fixed", "support" ];

model.model.lattice.type = "Lattice";
model.model.lattice.prefix = "beam_";
model.model.lattice.child.type = "specialCosseratRod";
model.model.lattice.child.dofNamesTrans = ["dx", "dy", "dz"];
model.model.lattice.child.dofNamesRot = ["rx", "ry", "rz"];
model.model.lattice.child.material_ey = [ 0., 0., 1. ];
model.model.lattice.child.material.type="ElastoPlasticRod";
model.model.lattice.child.material.cross_section = "rectangle";
model.model.lattice.child.material.side_length=[0.0015, 0.0015];
model.model.lattice.child.material.young = 210e9;
model.model.lattice.child.material.poisson_ratio=0.265;
model.model.lattice.child.material.density=8000.;
// Adapted to the Poisson's ratio and density of the steel used in the experiments
// Yield surface reported for microscopic J2-yield strength of 450 MPa, we need to scale it to 280 MPa (additional Factor is a fit)
// the numerical values are scaled down compared to the Herrnböck Paper, as the original model was for a side length of 2mm
model.model.lattice.child.material.yieldType = "SuperEllipse";
model.model.lattice.child.material.yieldStrength = ["280/450*205*1.5^2", "280/450*205*1.5^2", "280/450*467.5*1.5^2", "280/450*0.1175*1.5^3", "280/450*0.1175*1.5^3", "280/450*0.09375*1.5^3"];
model.model.lattice.child.material.yieldExponent = [2.68, 2.68, 1.75, 1.93, 1.93, 1.70];
// Hardening parameters are scaled to the hardening modulus of the Johnson Cook model (1750 MPa)
// versus assumed 20000 MPa in the original model (additional factor is a fit)
model.model.lattice.child.material.kinematicTensor  = ["1750/20000 *19014e+0*1.5^2","1750/20000 * 17547e+0*1.5^2","1750/20000 * 33121e+0*1.5^2","1750/20000 * 16069e-3*1.5^3","1750/20000 * 16743e-3*1.5^3","1750/20000 * 15552e-3*1.5^3"];
model.model.lattice.child.material.kinematicTensor += ["1750/20000 *17547e+0*1.5^2","1750/20000 * 19014e+0*1.5^2","1750/20000 * 33121e+0*1.5^2","1750/20000 * 16743e-3*1.5^3","1750/20000 * 16069e-3*1.5^3","1750/20000 * 15556e-3*1.5^3"];
model.model.lattice.child.material.kinematicTensor += ["1750/20000 *33121e+0*1.5^2","1750/20000 * 33121e+0*1.5^2","1750/20000 * 56864e+0*1.5^2","1750/20000 * 24578e-3*1.5^3","1750/20000 * 24578e-3*1.5^3","1750/20000 * 26757e-3*1.5^3"];
model.model.lattice.child.material.kinematicTensor += ["1750/20000 *16069e-3*1.5^3","1750/20000 * 16743e-3*1.5^3","1750/20000 * 24578e-3*1.5^3","1750/20000 * 16015e-6*1.5^4","1750/20000 * 15009e-6*1.5^4","1750/20000 * 12715e-6*1.5^4"];
model.model.lattice.child.material.kinematicTensor += ["1750/20000 *16743e-3*1.5^3","1750/20000 * 16069e-3*1.5^3","1750/20000 * 24578e-3*1.5^3","1750/20000 * 15009e-6*1.5^4","1750/20000 * 16015e-6*1.5^4","1750/20000 * 12715e-6*1.5^4"];
model.model.lattice.child.material.kinematicTensor += ["1750/20000 *15552e-3*1.5^3","1750/20000 * 15556e-3*1.5^3","1750/20000 * 26757e-3*1.5^3","1750/20000 * 12715e-6*1.5^4","1750/20000 * 12715e-6*1.5^4","1750/20000 * 10434e-6*1.5^4"];
// The edge factor is increased to 1.25 to account for the joint stiffening around the joints of the lattice
model.model.lattice.child.material.edge_factor = 1.25;
model.model.lattice.contact.type = "RodContact";
model.model.lattice.contact.radius=0.00075;
model.model.lattice.contact.penalty=562500.;

// the strike face (steel, 65.4 x 10 mm) is one piece with the lattice, the plunger hits it
model.model.impact.type = "ImpactBC";
model.model.impact.dof = "dy";
model.model.impact.radius = model.model.lattice.contact.radius;
model.model.impact.bodies = [ "face", "plunger" ];
model.model.impact.face.mass = "0.1308 / 25 * 1.5";
model.model.impact.face.tied = "ymax";
model.model.impact.face.width = 0.0654;
model.model.impact.face.offset = model.model.lattice.contact.radius;
model.model.impact.face.penalty = model.model.lattice.contact.penalty;
model.model.impact.plunger.mass = "1.199 / 25 * 1.5";
model.model.impact.plunger.velocity = -71.;
model.model.impact.plunger.touches = "face";
model.model.impact.plunger.offset = 5e-3; // gap to the face at the start
// stiffness of the aluminium plunger (72 GPa, a block of 20 mm as in the FE model of the paper) and the steel face
// (210 GPa, 10 mm) in series, 1 / sum(L / E A)
model.model.impact.plunger.penalty = 3e8;

model.model.fixed.type = "Dirichlet";
model.model.fixed.nodeGroups = [ "all", "all", "all", "ymin" ];
model.model.fixed.dofs = [ "dz", "rx", "ry", "rz" ];
model.model.fixed.factors = [ 0., 0., 0., 0. ];

// the base plate as a spring
model.model.support.type = "SpringMass";
model.model.support.boundary = "ymin";
model.model.support.springs = [ "plate1"];
model.model.support.plate1.extentVector = [ 0., -0.01, 0.];
model.model.support.plate1.nElem = 4;
model.model.support.plate1.pElem = 1;
model.model.support.plate1.type = "specialCosseratRod";
model.model.support.plate1.dofNamesTrans = [ "dx", "dy", "dz" ];
model.model.support.plate1.dofNamesRot = [ "rx", "ry", "rz" ];
model.model.support.plate1.material_ey = [0., 0., 1.];
model.model.support.plate1.material = "ElasticRod"
  {
    young = 210e9;
    poisson_ratio = 0.265;
    density = 8000.;
    cross_section = "rectangle";
    side_length = ["0.18", "1.5e-3"];
  };

// OUTPUTS
Output.modules = [ "groupOut", "disp", "paraview" ];
Output.groupOut.type = "GroupOutput";
Output.groupOut.nodeGroups = [ "plunger", "face", "plate1_bot" ];
Output.groupOut.dofs = "dy";
Output.disp.type = "Sample";
Output.disp.file = "$(CASE_NAME)/disp.gz";
Output.disp.separator = ",";
Output.disp.dataSets = [ "t", "potentialEnergy", "dissipatedEnergy", "kineticEnergy", "momentum_y", "plunger.disp.dy", "plunger.velo.dy", "face.disp.dy", "face.velo.dy", "plate1_bot.resp.dy", "-1 * face.disp.dy / SIZE.Y" ];
Output.paraview.type = "ParaView";
Output.paraview.groups = [ "beams","plate1" ];
Output.paraview.beams.disps = ["dx", "dy", "dz"];
Output.paraview.beams.otherDofs = ["rx", "ry", "rz"];
Output.paraview.beams.el_data = [ "mat_strain", "mat_stress", "plast_strain" ];
Output.paraview.beams.node_data = ["fres", "F_contact", 'kineticEnergy', 'mass'];
Output.paraview.beams.shape = "Line2";
Output.paraview.plate1 = Output.paraview.beams;
Output.paraview.plate1.el_data = [ "mat_strain", "mat_stress" ];
Output.paraview.plate1.node_data = ["fres"];
Output.paraview.output_format = "$(CASE_NAME)/visual/step%i";
Output.paraview.sampleWhen = "t % 1e-5 < deltaTime";

// LOGGING
log.pattern = "*.warn";
log.file = "-";
