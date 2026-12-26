\page integratorbenchmarks Integrator Benchmarks
The integrator tests check the explicit time integrators at fixed time steps against exact solutions and published results. `tests/testing.mk` lists the runs; the scripts evaluate them.

The integrators use the lumped mass by default. Tests 1 and 6 use the consistent mass (`Solver.integrator.mass = "consistent"`), Tests 2 and 3 are run with both, and Tests 4, 5 and 7 use the lumped mass.

# Test Cases
## Test 1
Convergence order of the motion (first figure) and of the energy error (second) of a vibrating cantilever with an initial tip velocity and a dead tip force, over about one and a half periods of the first mode, for each integrator at four step sizes (`MilneDevice`: five). There is no closed-form solution of this large-deflection motion: the motion is compared with the run at half the step (largest difference over the run), and the energy with its conservation. `MilneDevice` at a fixed step is the first-order Adams-Bashforth-Moulton scheme; it damps fast modes and therefore runs to t = 0.02 only. In 3D the element does not conserve the energy exactly: its internal force (Petrov–Galerkin) is not the gradient of the energy, with an error of second order in the element size. So in 3D the energy of each run is compared with the run at half the step, and a third figure shows the energy error of the element against the element size, from rest with a motion out of the plane (8, 16, 32 elements). For the energy of `MilneDevice` in 3D the coarsest step is not yet in the asymptotic range and is left out of the order.

![Test 1a Results](integrator1a_result.png)
![Test 1b Results](integrator1b_result.png)
![Test 1c Results](integrator1c_result.png)

## Test 2
Axial wave in a bar (100 elements) under a constant end force, from rest, over three wave cycles, against the exact d'Alembert solution: displacement of the loaded end and reaction at the fixed end, where every wave front has to arrive within three elements.

The oscillations near the wave fronts come from the dispersion of the mesh, not from the integrators; `MilneDevice` damps them.

- Consistent mass (first two figures): short waves travel faster than the wave speed c, so the oscillations run ahead of the fronts, see [Gabriel et al. (2010)](https://doi.org/10.1016/j.cam.2009.08.043).
- Lumped mass (last two figures): short waves travel slower than c, so the fronts arrive late and the oscillations trail them.

The test also checks the stability limit of the time step. The critical step of `LeapFrog` is 2/omega, where omega is the highest element frequency: 2 c / h with the lumped and 2 sqrt(3) c / h with the consistent mass (h: element length). `Solver.integrator.cflFactor` sets the time step as a multiple of the critical step. The figures of these runs are in `result.pdf`.

- `LeapFrog` is stable at a factor of 0.99 and unstable at 1.01, for both masses. With the lumped mass at exactly 1.0 the nodal solution is exact (Krieg, Key 1973).
- The adaptive integrators keep their step at or below the factor times their own stability limit (omega dt = 1 for `MilneDevice`, 1.732 for ode23, 0.997 for ode45). With a factor of 0.99 and a loose `precision` they run at this limit and stay stable.

![Test 2a Results](integrator2a_result.png)
![Test 2b Results](integrator2b_result.png)
![Test 2c Results](integrator2c_result.png)
![Test 2d Results](integrator2d_result.png)

## Test 3
First two bending frequencies of a slender (L / r = 50) and a stubby (L / r = 10) cantilever after a small tip velocity, from the spectrum of the tip displacement over ten periods, against the clamped-free frequency equation of the Timoshenko beam (Table 9 and Eqs. 109, 110 of [Han, Benaroya, Wei (1999)](https://doi.org/10.1006/jsvi.1999.2257), checked against their example of Sect. 3.5) with the shear coefficient of [Cowper (1966)](https://doi.org/10.1115/1.3625046). On 16 elements LeapFrog for the slender (left) and all integrators for the stubby one (middle); LeapFrog on 16, 32 and 64 elements, where the frequencies converge with the mesh at second order (right). The same with the lumped mass (figures d to f): both modes are underestimated by about 0.1 % on 16 elements (limit 0.2 %), where the consistent mass overestimates mode 2 by up to 1 %.

![Test 3a Results](integrator3a_result.png)
![Test 3b Results](integrator3b_result.png)
![Test 3c Results](integrator3c_result.png)
![Test 3d Results](integrator3d_result.png)
![Test 3e Results](integrator3e_result.png)
![Test 3f Results](integrator3f_result.png)

## Test 4
Freely spinning rigid body of [Krysl, Endres (2005)](https://doi.org/10.1002/nme.1272), Sect. 4.1, close to its intermediate axis (Dzhanibekov effect), as a stiff rod of one element: the angular velocity in the body frame against their Fig. 3 (read from the vector graphics of the figure, `ref_data/test4_ref_omega.csv`), left, and the convergence of LeapFrog, right. LeapFrog converges at second order.

![Test 4a Results](integrator4a_result.png)
![Test 4b Results](integrator4b_result.png)

## Test 5
Pure rotation of the free rigid body of [Holzinger, Gerstmayr (2021)](https://doi.org/10.1007/s11044-021-09778-w), Sect. 7.1.2 (with epsilon = 0), about its axis 2 over 100 s, as a stiff rod of one element: the rotation vector against their analytical solution, Eq. (73), while it passes |theta| = 2 pi, 4 pi, ... (left), and the deviation from it (right).

![Test 5a Results](integrator5a_result.png)
![Test 5b Results](integrator5b_result.png)

## Test 6
Flying spaghetti of [Simo, Vu-Quoc (1988)](https://doi.org/10.1016/0045-7825(88)90073-4) and [Simo, Tarnow, Doblaré (1995)](https://doi.org/10.1002/nme.1620380903), with the parameters of [Kinon, Eugster, Betsch (2026)](https://doi.org/10.1016/j.cma.2026.118966), Sect. 6.1, and the load at the lower end as in Fig. 2 of Simo et al.: total energy (left) and momenta (middle) against Figs. 5 and 6 of Kinon et al. (read from the vector graphics of the figures, `ref_data/test6_ref_*.csv`), the centre of mass against their Eq. (75), and the convergence of LeapFrog after their Eq. (76) (right): position and velocity of the loaded end against the run at half the step, at second order without the coarsest step. In the free flight, the energy and the angular momentum of the model (from its mass matrix) and after their Eq. (108) with J are checked for LeapFrog and `EmbeddedRK`. Not checked, only run through: `MilneDevice` in the free flight, which damps by construction.

![Test 6a Results](integrator6a_result.png)
![Test 6b Results](integrator6b_result.png)
![Test 6c Results](integrator6c_result.png)

## Test 7
The bar of test 2 with Kelvin-Voigt damping (`dampingTime` and `bulkViscosity`), over one wave cycle, against the exact solution as a sum over the modes of the bar: displacement of the loaded end (left) and reaction at the fixed end (right). The work of the force must be the sum of the potential, kinetic and viscous energy. `LeapFrog` is stable at 0.99 and unstable at 1.01 times its critical step, which the damping shortens.

![Test 7 Results](integrator7_result.png)
