///////////////////////////////////
/////// ADAPTIVE LOAD STEPS ///////
///////////////////////////////////

// Cantilever with the section of test 3 under an end moment beyond yield, loaded with adaptive steps. The first load step
// is 20 times the whole load: it does not converge, so it has to be undone and repeated with smaller steps. If it is not
// undone, the next steps start from useless displacements and end with whole turns too many.
// Compared in test6.py with the exact solution of the stress resultant model.

// PROGRAM_CONTROL
control.runWhile = "loadScale < 1";

// SOLVER
Solver.modules = [ "solver" ];
Solver.solver.type = "AdaptiveStep";
Solver.solver.loadIncr = 20.;
Solver.solver.minIncr = 1e-4;
Solver.solver.maxIncr = 0.1;
Solver.solver.nonlin.maxIter = 25;
Solver.solver.nonlin.precision = 1e-6;

// SETTINGS
params.rod_details.material.type = "ElastoPlasticRod";
params.rod_details.material.young = "9*164.210e9*80.193e9/(3*164.210e9+80.193e9)";
params.rod_details.material.shear_modulus = 80.193e9;
params.rod_details.material.cross_section = "circle";
params.rod_details.material.radius = 1e-3;
params.rod_details.material.yieldType = "SuperEllipse";
params.rod_details.material.yieldStrength = [ 700., 700., 1470., 0.62, 0.62, 0.56 ];
params.rod_details.material.yieldExponent = [ 2.04, 2.04, 1.76, 2.09, 2.09, 1.73 ];
params.rod_details.material.kinematicTensor = [19014e+0, 17547e+0, 33121e+0, 16069e-3, 16743e-3, 15552e-3,
                                               17547e+0, 19014e+0, 33121e+0, 16743e-3, 16069e-3, 15556e-3,
                                               33121e+0, 33121e+0, 56864e+0, 24578e-3, 24578e-3, 26757e-3,
                                               16069e-3, 16743e-3, 24578e-3, 16015e-6, 15009e-6, 12715e-6,
                                               16743e-3, 16069e-3, 24578e-3, 15009e-6, 16015e-6, 12715e-6,
                                               15552e-3, 15556e-3, 26757e-3, 12715e-6, 12715e-6, 10434e-6];
// the load steps are large: smaller sub-increments than the default, so that the plastic update is accurate enough
params.rod_details.material.substepYield = 0.002;

// end moment: 0.8 N m, the section yields at 0.62 N m
params.force_model.type = "LoadScale";
params.force_model.scaleFunc = "loadScale";
params.force_model.model.type = "Neumann";
params.force_model.model.initLoad = 1.;
params.force_model.model.nodeGroups = [ "free" ];
params.force_model.model.dofs = [ "rz" ];
params.force_model.model.factors = [ 0.8 ];

// include model and i/o files
include "input.pro";
include "model.pro";
include "output.pro";

model.model.model.diriFixed.nodeGroups += [ "fixed_right", "fixed_right", "fixed_right" ];
model.model.model.diriFixed.dofs += model.model.model.lattice.child.dofNamesRot;
model.model.model.diriFixed.factors += [ 0., 0., 0. ];

log.pattern = "*.info";
Output.modules = [ "loadextent", "disp", "resp" ];
