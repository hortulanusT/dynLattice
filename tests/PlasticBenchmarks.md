\page plasticbenchmarks Plastic Benchmarks
The plastic tests validate the correct implementation of the inelastic material behavior of the beam, as well as the explicit return mapping scheme.

# Test Cases
## Test 1
Test 1 implements Example 5.1 from [Smriti, Kumar, Steinmann (2021)](https://doi.org/10.1002/nme.6566). This example shows the plastic behavior of a cantilever beam under a constant twist, being subjected to axial tension and compression. The hardening observed is a result of the multi-axial loading condition and can be viewed as *geometric hardening*, as no hardening is present in the considered material parameters. The custom implementation shows an excellent agreement with the results from literature

![Test 1 Results](plastic1_result.png)

## Test 2
Test 2 implements Example 5.2 from [Smriti, Kumar, Steinmann (2021)](https://doi.org/10.1002/nme.6566). This example shows the plastic behavior of a cantilever beam subjected to axial tension and compression with the effects of either isotropic or kinematic hardening present in the material model. Both, case a) *isotropic hardening* and case b) *kinematic hardening* show an excellent agreement with the results from literature.

![Test 2a Results](plastic2a_result.png)
![Test 2b Results](plastic2b_result.png)

## Test 3
Test 3 implements Example 5.4 from [Herrnböck, Kumar, Steinmann (2023)](https://doi.org/10.1007/s00466-022-02204-8). This example shows the complex elasto-plastic deformation of a beam under three-dimensional loading conditions. The custom implementation shows good agreement with the reported results from an \f$FE^2\f$ approach. The differences are similar to the ones reported in the referenced publication.

![Test 3 Results](plastic3_result.png)

## Test 4
Test 4 bends a short rod to +8 %, -8 % and +8 % outer fibre strain, with the section of test 3, and compares the moment over the whole cycle with the exact solution of the stress resultant model. It also checks the moment at first yield and that the work of the moment equals the stored energy plus the dissipation. It uses small load steps (1000 per phase). The integral over the section of J2 fibres with linear hardening, a simplified form of the micro model behind the yield surface of [Herrnböck, Kumar, Steinmann (2021)](https://doi.org/10.1007/s00466-020-01957-4), is shown for comparison and not judged.

![Test 4 Results](plastic4_result.png)

## Test 5
Test 5 repeats test 4 with 40 times larger load steps (25 instead of 1000 per phase, 0.85 yield curvatures per step), against the same exact solution and energy balance. It checks the sub-increments of the plastic update (`substepYield = 0.02`, the default). The return mapping (convex cutting plane, [Simo, Hughes (1998)](https://doi.org/10.1007/b98904), Box 3.6) is only first order in the strain increment, so large increments are split into parts that each overshoot the yield surface only slightly. The result then hardly depends on the load step: at this step size the whole cycle is off by about 0.6 %, compared with about 11 % without sub-increments.

![Test 5 Results](plastic5_result.png)

## Test 6
Test 6 loads a cantilever with the section of test 3 by an end moment of 1.3 times the yield moment, with adaptive load steps (`AdaptiveStep`). The first load step is 20 times the whole load. It does not converge, so the solver has to undo it and try again with smaller steps; if it did not undo it, the rod would end with whole turns too many. Afterwards the steps grow again. The moment is constant along the rod, so the exact solution of the stress resultant model is known, and the end rotation is compared with it after every accepted load step.

![Test 6 Results](plastic6_result.png)

## Test 7
Test 7 loads the cantilever of test 6 by forces in all directions and a moment, so that it yields under combined bending, torsion, shear and tension. It checks that the global Newton-Raphson solver converges quadratically: in the last load step every residual is at most 10 times the square of the one before. The load step before is not judged: yielding begins there, and the set of yielding points changes between the iterations. This only holds if the material returns the exact derivative of its plastic update ([Starman et al. (2014)](https://doi.org/10.1016/j.cma.2013.12.012), see \ref physics); with the elastic stiffness the residual only falls by a nearly constant factor.

![Test 7 Results](plastic7_result.png)
