\page physics Physics notes

Design decisions that can look like mistakes in the code. Defaults and input options are explained in \ref integratordefaults and \ref contactstiffness.

# Rotations
- Rotations live on SO(3): updates are multiplicative (exponential map), never component-wise additions. The explicit integrators keep the rotation vectors continuous beyond |φ| = π (in 3D a vector near 2π whose axis changes can still jump). `logMat` is robust up to π.
- Static runs are the exception: they add the rotation dofs, and T(θ) is singular at |θ| = 2π. So the state vector holds the total rotation, while Λ and T(θ) use θ minus a shift of whole turns per node (`SpecialCosseratRodModel::updateRotShift_`, `SolverNames::ROT_SHIFT`), updated between load steps. Anything that turns a static rotation dof into a rotation must subtract the shift.
- Prescribed rotation values are components of the total vector, not rotations about an axis.

# Rod element
- The element is the Petrov–Galerkin element of [Jelenić, Crisfield (1999)](https://doi.org/10.1016/S0045-7825(98)00249-7): internal force and tangent use different shape functions. The equations are in the class description of `SpecialCosseratRodModel`.
- By design the internal force in 3D is not exactly the gradient of the energy, so the energy is not conserved exactly: see Test 1 in \ref integratorbenchmarks.

# Mass
- The rotational inertia is lumped per node, also with the consistent mass.
- `updateWhen = false` keeps the mass of the first step. In 2D the results are identical, in 3D it would freeze the rotational inertia.
- The gyroscopic force ω × (Mω) is added for both mass types. Only the `DIAGONAL` mode (models without rotation dofs) has none.

# Time integration
- `LeapFrog` is velocity Verlet: displacement, velocity and acceleration are all stored at the full step. The gyroscopic force at the end of the step uses a predicted velocity.
- All explicit schemes evaluate the force at the start of a step at `t_n` (`getStartForce_`).
- The highest element frequency is computed once, from the undeformed mesh.

# Contact
- There is one penalty per contact pair, not scaled with the element length.
