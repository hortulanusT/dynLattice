///////////////////////////////////
////// ONE ROD AGAINST A PLATE ////
///////////////////////////////////

// Rod A of test 3a alone, with a plate on the symmetry plane y = 0 instead of rod B. With twice the penalty of the
// rod contact, the plate acts on the tip exactly as rod B did, so rod A must move as in test 3a. It also flies
// sideways, which a plate without friction must not change.

include "test3a.pro";

Input.groupInput.nodeGroups = [ "rodA", "plate" ];
Input.groupInput.rodA.ybounds = [ -2., -0.01 ];
Input.groupInput.plate.xbounds = [ 1.5, 3. ];

// the plate: its surface goes through the nodes of the group (offset 0), normal to dy
model.model.plateContact.type = "PlateContact";
model.model.plateContact.radius = model.model.lattice.contact.radius;
model.model.plateContact.plates = [ "plate" ];
model.model.plateContact.plate.dof = "dy";
model.model.plateContact.plate.offset = 0.;
model.model.plateContact.plate.penalty = 200000.;

// The contact only acts along dy. Hold the plate in all its dofs, or its nodes move freely.
model.model.models = [ "lattice", "plateContact", "init", "hold" ];
model.model.hold.type = "Dirichlet";
model.model.hold.nodeGroups = [ "plate", "plate", "plate", "plate", "plate", "plate" ];
model.model.hold.dofs = [ "dx", "dy", "dz", "rx", "ry", "rz" ];
model.model.hold.factors = [ 0., 0., 0., 0., 0., 0. ];

model.model.init.veloGroups = [ "rodA", "rodA", "rodA" ];
model.model.init.veloDofs = [ "dy", "dx", "dz" ];
model.model.init.veloVals = [ 1., 0.3, 0.2 ];

// the plate reaction of every step
Output.loadextent.nodeGroups = [ "rodA", "plate" ];
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "deltaTime", "plate.resp.dy" ];
Output.resp.dataSets = [ "t", "rodA.resp.dy", "plate.resp.dy" ];
