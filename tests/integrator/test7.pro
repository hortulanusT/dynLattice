///////////////////////////////////
/////// DAMPED AXIAL WAVE /////////
///////////////////////////////////

// The bar of test 2 with Kelvin-Voigt damping. Both inputs of the damping add up: with the element length 0.01 and the
// wave speed 1 the damping time is 0.044 + 0.6 * 0.01 / 1 = 0.05.

include "test2.pro";

Input.input.file = "tests/integrator/test2.geo";
Solver.integrator.mass = "lumped";
model.model.rodMesh.child.material.dampingTime = 0.044;
model.model.rodMesh.child.material.bulkViscosity = 0.6;

Output.sampling.header = "t,dy,E_pot,E_kin,E_visc,reaction";
Output.sampling.dataSets = [ "t", "free.disp.dy", "potentialEnergy", "kineticEnergy", "viscousEnergy", "fixed.resp.dy" ];
