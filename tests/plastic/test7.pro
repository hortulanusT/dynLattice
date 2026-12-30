///////////////////////////////////
/////// CONVERGENCE RATE //////////
///////////////////////////////////

// Cantilever with the section of test 3, bent, twisted, sheared and stretched beyond yield, so that no force component is
// zero. With the exact derivative of the plastic update (tangentType) the global Newton-Raphson solver converges
// quadratically. test7.py reads the residuals from the log.

// PROGRAM_CONTROL
control.runWhile = "i < 10";

// SOLVER
Solver.modules = [ "solver" ];
Solver.solver.type = "Nonlin";
Solver.solver.maxIter = 100;
Solver.solver.precision = 1e-9;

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

// forces [N] and moment [N m] at the free end, in 10 equal steps
params.force_model.type = "Neumann";
params.force_model.loadIncr = 0.1;
params.force_model.nodeGroups = [ "free", "free", "free", "free" ];
params.force_model.dofs = [ "dx", "dy", "dz", "ry" ];
params.force_model.factors = [ 9., 20., 5., 0.15 ];

// include model and i/o files
include "input.pro";
include "model.pro";
include "output.pro";

model.model.model.diriFixed.nodeGroups += [ "fixed_right", "fixed_right", "fixed_right" ];
model.model.model.diriFixed.dofs += model.model.model.lattice.child.dofNamesRot;
model.model.model.diriFixed.factors += [ 0., 0., 0. ];

log.pattern = "*.info";
Output.modules = [ "loadextent", "disp", "resp" ];
