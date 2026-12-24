\page contactbenchmarks Contact Benchmarks
The contact tests validate the contact formulation and implementation of the current framework.

# Test Cases
## Test 1
Test 1 implements Example 2 from [Zavarise, Wriggers (2000)](https://doi.org/10.1002/1097-0207(20001120)49:8%3C977::AID-NME986%3E3.0.CO;2-C) without friction. In this example, a cantilever beam is pushed against a beam fixed on both ends and the resulting contact forces are recorded. The custom implementation shows good agreement with the results from literature.

![Test 1 Results](contact1_result.png)

## Test 2
Two free elastic rods crossing at a right angle fly towards each other. They touch several times while they vibrate, and must not pass through each other (left), keep their total momentum (middle) and their energy during the whole run (right): the question of Section 7.2 of [Meier, Wall, Popp (2017)](https://doi.org/10.1016/j.cma.2016.11.028), whose example uses two materials and another penalty law, so that only the conservation is compared. The energy includes the penalty energy of the contact, which is stored while the rods touch.

![Test 2a Results](contact2a_result.png)
![Test 2b Results](contact2b_result.png)
![Test 2c Results](contact2c_result.png)

## Test 3a
Two equal free rods on one line meet tip to tip through the rod contact (left). As for equal elastic bars, the velocities are exchanged after a contact of 2 L / c (middle), which the rods reach with the mesh: the momentum of a rod after the impact is -0.965, -0.976 and -0.983 of its start for 10, 20 and 40 elements. An attractive contact force lets the tips pass through each other, and fails this test. As in test 2, the energy includes the penalty energy of the contact, which is stored while the tips touch, and is checked over the whole run (right). The contact is much stiffer than the rods and no time step is given, so the test also checks the automatic step: it must shrink while the tips touch and grow back afterwards, otherwise the energy is not kept.

![Test 3a, figure a](contact3a_a_result.png)
![Test 3a, figure b](contact3a_b_result.png)
![Test 3a, figure c](contact3a_c_result.png)

## Test 3b
Two free joints of four struts each meet head-on. All element pairs at the two joints are then closed, but a joint must be no stiffer than a node inside a rod: the contact energy (middle) must be that of four springs between the joints, not of the 16 element pairs. This is exact while the struts point away from the other joint, where the joints are the closest points of every pair. The joints must part again (left) without crossing, and the energy is kept over the whole run (right).

![Test 3b, figure a](contact3b_a_result.png)
![Test 3b, figure b](contact3b_b_result.png)
![Test 3b, figure c](contact3b_c_result.png)

## Test 3c
Rod A of test 3a alone meets a rigid plate on the symmetry plane instead of rod B. With twice the penalty of the rod contact, the plate acts on the tip exactly as rod B did, so the tip must move as in test 3a (left), with the same time steps and half the energy. The rod also flies sideways, which a plate without friction must not change. The plate reaction (middle) is part of the response of the plate's node group and gives the rod's change of momentum; the energy is kept (right).

![Test 3c, figure a](contact3c_a_result.png)
![Test 3c, figure b](contact3c_b_result.png)
![Test 3c, figure c](contact3c_c_result.png)

## Test 3d
Rod A of test 3a hits rod B, which is at rest and is thrown against a rigid plate. Both penalties are `"auto"`. Contact force over overlap must be the stiffness from Hertz theory, 0.75 E* R, for the two rods, and twice that for the rod and the plate.

![Test 3d Results](contact3d_result.png)

## Test 3e
Test 3a with the default time step. In a stiff contact, a step that is only stable is too long: the rods would rebound with several times their energy. The step is therefore also limited by the contact alone, and the energy must stay within 5 %.

![Test 3e Results](contact3e_result.png)

## Test 3f
Two free rods meet as in test 3a, with damping in a contact so soft that they move like rigid bodies. The momentum after the impact (left) must be that of two masses with a spring and a dashpot that never pulls ([Schwager, Pöschel (2007)](https://doi.org/10.1007/s10035-007-0065-z)). The energy is kept if the loss in the damping is counted (right).

![Test 3f Results](contact3f_result.png)

## Test 4a
A rigid striker (`ImpactBC`) with the mass of the rod hits the free end of an elastic rod, which is clamped at the other end. Until the wave in the rod returns from the clamp after 2 L / c, the rod resists with E A / c times the velocity of its tip, so the striker slows down as exp(-t c / L) (left, dashed). The energy is kept over the whole run (right).

![Test 4a, figure a](contact4a_a_result.png)
![Test 4a, figure b](contact4a_b_result.png)

## Test 4b
A rigid plunger hits a rigid face, which is tied to the end of the same rod and three times lighter. After the elastic collision the plunger keeps half of its velocity and flies freely. The face starts with 1.5 times the velocity of the plunger, and the rod slows it down as the striker in test 4a (left, dashed). The energy is kept over the whole run, also when the two bodies meet again (right).

![Test 4b, figure a](contact4b_a_result.png)
![Test 4b, figure b](contact4b_b_result.png)
