///////////////////////////////////
/// TIP TO TIP, DEFAULT TIME STEP //
///////////////////////////////////

// Test 3a with the default time step instead of a very small one. A step that is only stable is too long for this
// stiff contact: the energy would grow to several times its start.

include "test3a.pro";

// without cflFactor: the default
Solver.integrator = { type = "LeapFrog"; dofs_SO3 = [ "rx", "ry", "rz" ]; updateWhen = false; };

Input.groupInput.nodeGroups = [ "rodA", "rodB", "tipA", "tipB" ];
Input.groupInput.tipA.ybounds = [ -0.07, -0.05 ];
Input.groupInput.tipB.ybounds = [ 0.05, 0.07 ];
Output.loadextent.nodeGroups = [ "rodA", "rodB", "tipA", "tipB" ];
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "deltaTime", "tipA.disp.dy", "tipB.disp.dy" ];
