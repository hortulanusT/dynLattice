///////////////////////////////////
////// TWO FREE JOINTS, HEAD-ON ///
///////////////////////////////////

// As test 3a, but two joints of four struts each meet (test3b.geo). A joint must be no stiffer in contact than a node
// inside a rod: every element pair at the joints is closed, and together they must act as the four springs of two such
// nodes, not as 16.

include "test3a.pro";

// the two joint nodes, sampled together with the contact energy of the same step
Input.groupInput.nodeGroups = [ "rodA", "rodB", "jointA", "jointB" ];
Input.groupInput.jointA.ybounds = [ -0.061, -0.059 ];
Input.groupInput.jointB.ybounds = [ 0.059, 0.061 ];
Output.loadextent.nodeGroups = [ "rodA", "rodB", "jointA", "jointB" ];
Output.disp.dataSets = [ "t", "potentialEnergy", "kineticEnergy", "contactEnergy", "jointA.disp.dy", "jointB.disp.dy" ];
