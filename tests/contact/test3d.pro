///////////////////////////////////
//// CONTACT STIFFNESS "AUTO" /////
///////////////////////////////////

// Rod A of test 3a hits rod B, which is at rest and is thrown against a plate. The penalties of both contacts are
// "auto", and the time step is the default one.

include "test3a.pro";

// without cflFactor: the default
Solver.integrator = { type = "LeapFrog"; dofs_SO3 = [ "rx", "ry", "rz" ]; updateWhen = false; };

Input.groupInput.nodeGroups = [ "rodA", "tipA", "tipB", "topB", "plate" ];
Input.groupInput.rodA.ybounds = [ -2., -0.01 ];
Input.groupInput.tipA.ybounds = [ -0.07, -0.05 ];
Input.groupInput.tipB.ybounds = [ 0.05, 0.07 ];
Input.groupInput.topB.ybounds = [ 1.05, 1.07 ];
Input.groupInput.plate.xbounds = [ 1.5, 3. ];

model.model.lattice.contact.penalty = "auto";

model.model.plateContact.type = "PlateContact";
model.model.plateContact.radius = model.model.lattice.contact.radius;
model.model.plateContact.plates = [ "plate" ];
model.model.plateContact.plate.dof = "dy";
model.model.plateContact.plate.penalty = "auto";

model.model.models = [ "lattice", "plateContact", "init", "hold" ];
model.model.hold.type = "Dirichlet";
model.model.hold.nodeGroups = [ "plate", "plate", "plate", "plate", "plate", "plate" ];
model.model.hold.dofs = [ "dx", "dy", "dz", "rx", "ry", "rz" ];
model.model.hold.factors = [ 0., 0., 0., 0., 0., 0. ];

model.model.init.veloGroups = [ "rodA" ];
model.model.init.veloDofs = [ "dy" ];
model.model.init.veloVals = [ 1. ];

// every step
Output.loadextent.nodeGroups = [ "tipA", "tipB", "topB", "plate" ];
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "deltaTime", "contactEnergy",
                         "tipA.disp.dy", "tipB.disp.dy", "topB.disp.dy", "plate.resp.dy" ];
Output.resp.dataSets = [ "t", "plate.resp.dy" ];
