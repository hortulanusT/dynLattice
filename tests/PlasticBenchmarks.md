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
Test 4 bends a short rod to +8 %, -8 % and +8 % outer fibre strain, with the section of test 3, and compares the moment over the whole cycle with the exact solution of the stress resultant model. It also checks the moment at first yield and that the work of the moment equals the stored energy plus the dissipation. The return mapping is first order in the load step, which is why the test uses 1000 steps per phase. The integral over the section of J2 fibres with linear hardening, a simplified form of the micro model behind the yield surface of [Herrnböck, Kumar, Steinmann (2021)](https://doi.org/10.1007/s00466-020-01957-4), is shown for comparison and not judged.

![Test 4 Results](plastic4_result.png)

## Test 5
Test 5 is test 4 with 25 instead of 1000 load steps per phase (0.85 yield curvatures per step) and the plastic update with sub-increments (`substepYield = 0.02`, the default), compared with the same exact solution of the stress resultant model and with the same energy balance. The cutting plane algorithm of the return mapping (convex cutting plane, [Simo, Hughes (1998)](https://doi.org/10.1007/b98904), Box 3.6) is first order in the strain increment; sub-incrementation splits each increment into parts whose elastic trial stays close to the yield surface, so that the result no longer depends on the load step. Without sub-increments the whole cycle is off by about 11 % at this step size, with them by about 0.6 %.

![Test 5 Results](plastic5_result.png)
