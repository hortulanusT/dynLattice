/**
 * @file SolverNames.h
 * @author Frans van der Meer, Til Gärtner
 * @brief file containing the names of the solver parameters and actions
 *
 */
#pragma once

struct SolverNames
{
  // params
  static const char *STEP_SIZE;
  static const char *STEP_SIZE_0;
  static const char *TERMINATE;
  static const char *ROT_DOFS; ///< names of the rotation dofs (rotation vectors), see GET_ROT_DOFS
  static const char *ROT_SHIFT; ///< static runs: shift of the rotation dofs, total minus reduced rotation vector
  static const char *LUMPED_MASS; ///< globdat (bool, set by ExplicitModule): rods assemble the translational mass lumped
  static const char *MAX_FREQUENCY; ///< highest element frequency [rad/s], see GET_MAX_FREQUENCY
  static const char *CONTACT_MODULUS; ///< globdat (double, set by LatticeModel): E / (1 - nu^2) of the rods, NAN if unknown
  static const char *CONTACT_STIFFNESS; ///< contact stiffness per dof, see GET_CONTACT_STIFFNESS
  static const char *INVERSE_MASS; ///< globdat (Vector, set by ExplicitModule): inverse lumped mass per translational dof

  // actions
  static const char *CHECK_COMMIT;
  static const char *SET_STEP_SIZE;
  static const char *GET_GYRO_VECTOR;   ///< only the gyroscopic part of GET_INT_VECTOR, added to INT_VECTOR: for an internal force without MATRIX2
  static const char *GET_ROT_DOFS;      ///< models with rotation dofs (rods) report their names in ROT_DOFS
  static const char *GET_MAX_FREQUENCY; ///< rods raise MAX_FREQUENCY to their highest element frequency
  static const char *GET_CONTACT_STIFFNESS; ///< contact models add the stiffness of their closed contacts to CONTACT_STIFFNESS
};
