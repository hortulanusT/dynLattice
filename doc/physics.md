\page physics Physics notes

Design decisions that can look like mistakes in the code. Defaults and input options are explained in \ref integratordefaults and \ref contactstiffness.

# Rotations
- Rotations live on SO(3): updates are multiplicative (exponential map), never component-wise additions. The explicit integrators keep the rotation vectors continuous beyond |φ| = π (in 3D a vector near 2π whose axis changes can still jump). `logMat` is robust up to π.
- Static runs are the exception: they add the rotation dofs, and T(θ) is singular at |θ| = 2π. So the state vector holds the total rotation, while Λ and T(θ) use θ minus a shift of whole turns per node (`SpecialCosseratRodModel::updateRotShift_`, `SolverNames::ROT_SHIFT`), updated between load steps. Anything that turns a static rotation dof into a rotation must subtract the shift.
- Prescribed rotation values are components of the total vector, not rotations about an axis.

# Rod element
- The element is the Petrov–Galerkin element of [Jelenić, Crisfield (1999)](https://doi.org/10.1016/S0045-7825(98)00249-7): internal force and tangent use different shape functions. The equations are in the class description of `SpecialCosseratRodModel`.
- By design the internal force in 3D is not exactly the gradient of the energy, so the energy is not conserved exactly: see Test 1 in \ref integratorbenchmarks.

# Plasticity
- The stress update is the convex cutting plane algorithm, [Simo, Hughes (1998)](https://doi.org/10.1007/b98904), Box 3.6. It is explicit: every iteration takes the flow direction at its present stress. It is only first order accurate, hence the sub-increments (\ref prop2).
- The global Newton-Raphson solver of static runs converges quadratically only with the derivative of this algorithm (consistent tangent), not with the tangent of the continuous equations. For an implicit update there is a closed formula, because its final state alone fulfils enough equations (Simo, Hughes, Sect. 3.6.2). The cutting plane result also depends on the path of the iterations, so there is no such formula (Remark 3.6.2).
- The derivative exists all the same: [Starman et al. (2014)](https://doi.org/10.1016/j.cma.2013.12.012) differentiate every iteration and carry the derivative along (`tangentType = "Recursive"`). With the plastic strain ε_p, its derivative P by the strain, the gradient g of the yield condition and the plastic multiplier δ of the iteration, each iteration adds
  - to the plastic strain: ε_p ← ε_p + δ g,
  - to its derivative: P ← P + g ⊗ dδ/dε + δ dg/dε.

  It starts from P = 0, the elastic stiffness K, and ends with the tangent K (I − P). The hardening parameters are treated in the same way. Over the sub-increments P is carried on, as in [Pérez-Foguet et al. (2001)](https://doi.org/10.1016/S0045-7825(00)00336-4).
- The code uses Eqs. 31 and 33 of Starman et al., not their Eq. 32: that one takes the gradient of the next iteration instead of the second derivatives, which is exact only for quadratic yield conditions.
- dg/dε needs the second derivatives of the yield condition. The code has them only for the super-ellipse; other yield conditions use differences of the whole stress update (`"Numerical"`), [Pérez-Foguet et al. (2000)](https://doi.org/10.1016/S0045-7825(99)00296-0).
- Convergence of the global residual r close to the solution, for each `tangentType`:
  - `"Recursive"`: quadratic, \f$r_{k+1} \approx C\,r_k^2\f$. The number of correct digits about doubles in every iteration.
  - `"Numerical"`: quadratic in practice. The differences have a relative error of about 1e-8, which only matters once the residual is near round-off.
  - `"Elastic"`: linear, \f$r_{k+1} \approx q\,r_k\f$, with q about \f$1 - K_t/K\f$ for the plastic stiffness \f$K_t\f$. The weaker the hardening, the closer q is to 1: with \f$K_t = 0.1\,K\f$ one more digit takes about 22 iterations. Without yielding the elastic stiffness is exact and all three converge quadratically.
- Exception: for exponents below 2 the second derivative of the super-ellipse is infinite at zero force. If a force stays zero, for example the axial force in pure bending, `"Recursive"` and `"Numerical"` also converge only linearly, but still much faster than `"Elastic"`.
- Far from the solution none of this holds: for large load steps the two consistent tangents can diverge. Smaller load steps help. Both also keep the numbers of sub-increments and iterations fixed, although they can change with the strain.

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
