///////////////////////////////////
////// DAMPED CONTACT, TWO RODS ///
///////////////////////////////////

// Two free rods meet tip to tip as in test 3a, but with damping in the contact. The contact is so soft that the rods (one
// element each) move like rigid bodies: two masses with a spring and a dashpot, whose rebound is known exactly.

include "test3a.pro";

control.runWhile = "t < 3.";
Solver.integrator.cflFactor = 0.2;

model.model.lattice.contact.penalty = 0.05;
model.model.lattice.contact.damping = 0.15;
model.model.init.veloVals = [ 0.05, -0.05 ];

Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "viscousEnergy", "contactDissipation" ];
Output.state.saveWhen = "t % 0.01 < deltaTime";
Output.paraview.sampleWhen = "t % 0.1 < deltaTime";
