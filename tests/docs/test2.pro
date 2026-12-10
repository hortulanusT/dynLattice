// PROGRAM_CONTROL
control.runWhile='ymax.disp.dy/SIZE.Y>-0.5 && ymax.velo.dy <= 0.';

// SOLVER
Solver.modules = [ "integrator" ];
Solver.integrator.type = "LeapFrog";
Solver.integrator.dofs_SO3 = ["rx", "ry", "rz"];
Solver.integrator.updateWhen = false;

// include model and i/o files
include "input.pro";
include "model.pro";
include "output.pro";
