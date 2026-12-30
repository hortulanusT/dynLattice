/**
 * @file ExplicitModule.h
 * @author Til Gärtner
 * @brief Base class for explicit time integration methods
 *
 * This module provides the foundation for explicit time integration schemes
 * with support for rotational degrees of freedom and adaptive time stepping.
 */

#pragma once

#include "utils/helpers.h"
#include <jem/base/ArithmeticException.h>
#include <jem/base/Array.h>
#include <jem/base/Class.h>
#include <jem/base/ClassTemplate.h>
#include <jem/base/System.h>
#include <jem/base/array/operators.h>
#include <jem/util/Event.h>
#include <jem/util/Properties.h>
#include <jem/util/PropertyException.h>
#include <jive/algebra/AbstractMatrix.h>
#include <jive/algebra/DiagMatrixObject.h>
#include <jive/algebra/FlexMatrixBuilder.h>
#include <jive/app/Module.h>
#include <jive/app/ModuleFactory.h>
#include <jive/fem/ElementGroup.h>
#include <jive/fem/ElementSet.h>
#include <jive/fem/NodeSet.h>
#include <jive/implict/Names.h>
#include <jive/implict/SolverInfo.h>
#include <jive/implict/SolverModule.h>
#include <jive/implict/utilities.h>
#include <jive/model/Actions.h>
#include <jive/model/Model.h>
#include <jive/model/StateVector.h>
#include <jive/solver/Solver.h>
#include <jive/solver/SolverParams.h>
#include <jive/solver/declare.h>
#include <jive/solver/utilities.h>
#include <jive/util/Constraints.h>
#include <jive/util/DenseTable.h>
#include <jive/util/DofSpace.h>
#include <jive/util/FuncUtils.h>
#include <jive/util/Globdat.h>
#include <jive/util/ItemSet.h>
#include <jive/util/XTable.h>

using jem::idx_t;
using jem::newInstance;
using jem::numeric::Function;

using jive::BoolVector;
using jive::IdxMatrix;
using jive::Properties;
using jive::Ref;
using jive::String;
using jive::StringVector;
using jive::Vector;
using jive::algebra::AbstractMatrix;
using jive::algebra::DiagMatrixObject;
using jive::algebra::FlexMatrixBuilder;
using jive::app::Module;
using jive::fem::ElementGroup;
using jive::fem::ElementSet;
using jive::fem::NodeSet;
using jive::implict::newSolverParams;
using jive::implict::SolverInfo;
using jive::implict::SolverModule;
using jive::model::ActionParams;
using jive::model::Actions;
using jive::model::Model;
using jive::model::StateVector;
using jive::solver::newSolver;
using jive::solver::Solver;
using jive::util::Constraints;
using jive::util::DenseTable;
using jive::util::DofSpace;
using jive::util::FuncUtils;
using jive::util::Globdat;
using jive::util::ItemSet;
using jive::util::XTable;

using jive_helpers::expVec;
using jive_helpers::logMat;
using jive_helpers::mul3;

//-----------------------------------------------------------------------
//   class ExplicitModule
//-----------------------------------------------------------------------

/// @brief Base class for explicit time integration schemes
/// @details Provides foundation for explicit solvers with support for rotational DOFs,
/// adaptive time stepping, and a consistent or lumped rod mass (input `mass`). The rotation dofs
/// (dofs_SO3, or if not given those the model reports with SolverNames::GET_ROT_DOFS) are
/// rotation vectors; they are updated with the exponential map, Lambda_new = exp(dt omega) Lambda_old,
/// their velocities being spatial angular velocities. All other dofs are updated additively.
///
/// One time step, from t_n to t_n + dt (called by JIVE's SolverModule::run in this order):
/// 1. advance: removes the published force of the last step, rebuilds the mass if it is outdated and moves the time
///    to t_n + dt.
/// 2. solve: the scheme. Takes the state at t_n from StateVector, stores the one at t_n + dt there, and gives its error
///    estimate as SolverInfo::RESIDUAL (0: none).
/// 3. commit: accepts the step or not and chooses the next dt. An accepted step is committed in all models; before that
///    the internal force is evaluated at the new state (unless getEndForce_ has done it), so that energies, contacts
///    and outputs belong to it.
/// 4. cancel: only after a rejected step. Back to the state at t_n; JIVE then starts again with advance.
///
/// The flags, when they become true and false:
///
/// flag            | true                                    | false
/// ----------------|-----------------------------------------|------------------------------------------------------
/// massValid_      | updateMass_                             | new dof space; advance with updMassStep_, unless massAtState_
/// massAtState_    | solve, if it built the mass at t_n + dt | next advance, rejected step
/// updMassStep_    | advance, if updateWhen holds            | advance, if not
/// fintCacheFresh_ | getEndForce_                            | commit, rejected step
/// fintCacheValid_ | commit                                  | getEndForce_, rejected step, new dof space
/// rotDofsValid_   | updateMass_                             | new dof space
///
/// A new scheme overrides init and solve (MilneDeviceModule is the shortest example):
/// - constructor: order_ and errorPower_; init: Super::init, then initStepCap_ with the stability limit
/// - start of solve: warnAboveCrit_, getStartForce_, getAcce; then limitStep_ if fintCacheValid_ is false, for
///   contacts that are closed at the start
/// - stages: updateVec (with rot = true for the displacements), StateVector::store, updateMass_ if updMassStep_ is set,
///   then getForce, which reads the stored state, and getAcce. A stage before the end of the step also sets
///   Globdat::TIME (EmbeddedRKModule)
/// - a scheme whose last evaluation is at the new state can use getEndForce_ for it (then commit does not evaluate the
///   force again), and sets massAtState_ if it built the mass there (then advance does not build it again)
class ExplicitModule : public SolverModule
{
 public:
  /// @brief Mass matrix formulation modes
  enum MassMode
  {
    DIAGONAL,  ///< Diagonal mass matrix (models without rotation dofs), inverted entry by entry
    LUMPED,    ///< Block-diagonal mass matrix (translation per dof, 3x3 rotation block per node), inverted per node
    CONSISTENT ///< Sparse mass matrix, solved with a sparse solver
  };

  JEM_DECLARE_CLASS(ExplicitModule, SolverModule);

  /// @name Property identifiers
  /// @{
  static const char *TYPE_NAME;  ///< Module type name
  static const char *SO3_DOFS;   ///< SO(3) DOF types property (default: the rotation dofs reported by the model)
  static const char *LEN_SCALE;  ///< Length scale property
  static const char *ROT_SCALE;  ///< Rotation scale property (length; default: the length scale)
  static const char *MASS_MATRIX; ///< globdat key of the published mass matrix
  static const char *MASS_TYPE;   ///< Mass of the rods: "lumped" (default) or "consistent"
  static const char *CFL_FACTOR;  ///< Time step as a fraction of the stability limit (0: off)
  static const double CFL_DEFAULT; ///< Default cflFactor
  static const double CONTACT_FACTOR; ///< Largest step in contact as a fraction of 2 / omega_contact
  static const double CONTACT_GROWTH; ///< Largest growth per step of the step limited by contact
  static const double DIVERGED; ///< A displacement above this multiple of the model size stops the run
  /// @}

  /// @brief Initialize the module
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  /// @return Module status
  virtual Status init(const Properties &conf,
                      const Properties &props,
                      const Properties &globdat) override;

  /// @brief Shutdown the module
  /// @param[in] globdat  Global data container
  virtual void shutdown(const Properties &globdat) override;

  /// @brief Configure the module from properties
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  virtual void configure(const Properties &props,
                         const Properties &globdat) override;

  /// @brief Get current module configuration
  /// @param[out] props  Actually used configuration properties (output)
  /// @param[in] globdat  Global data container
  virtual void getConfig(const Properties &props,
                         const Properties &globdat) const override;

  /// @brief Advance to next time step
  /// @param[in] globdat  Global data container
  virtual void advance(const Properties &globdat) override;

  /// @brief Solve current time step (pure virtual)
  /// @param[out] info  Solver information
  /// @param[in] globdat  Global data container
  virtual void solve(const Properties &info,
                     const Properties &globdat) override = 0;

  /// @brief Cancel current solution attempt
  /// @param[in] globdat  Global data container
  virtual void cancel(const Properties &globdat) override;

  /// @brief Compute next step size and commit solution
  /// @param[in] globdat  Global data container
  /// @return true if step can be accepted
  virtual bool commit(const Properties &globdat) override;

  /// @brief Set convergence precision
  /// @param[in] eps  Convergence tolerance
  virtual void setPrecision(double eps) override;

  /// @brief Get current convergence precision
  /// @return Current convergence tolerance
  virtual double getPrecision() const override;

 protected:
  /// @brief Protected constructor
  /// @param[in] name  Module name
  explicit ExplicitModule(const String &name = "");

  /// @brief Protected destructor
  virtual ~ExplicitModule();

  /// @brief Update mass matrix
  /// @param[in] globdat  Global data container
  void updateMass_(const Properties &globdat);

  /// @brief Mass, stored force and rotation dofs are outdated (connected to the DofSpace events)
  void invalidate_();

  /// @brief Evaluate the internal force at the committed state
  /// @param[in] globdat  Global data container
  void evalCommittedForce_(const Properties &globdat);

  /// @brief Publish the internal force of the committed state in globdat
  /// Not compatible with TangentOutputModule.
  /// Unless the mass is diagonal (no rotation dofs), a reference to the mass matrix of the
  /// finished step is published as well (MASS_MATRIX), so that output modules can evaluate
  /// the gyroscopic force on demand (GET_GYRO_VECTOR); the solver itself does not use it.
  /// @param[in] globdat  Global data container
  void publishCommittedForce_(const Properties &globdat);

  /// @brief Remove the published forces again (they are no longer valid)
  /// @param[in] globdat  Global data container
  void dropCommittedForce_(const Properties &globdat);

  /// @brief LUMPED: read the inverse entries and the rotation blocks from the sparse mass matrix
  void updBlocks_();

  /// @brief Rebuild the rotational DOF mask from rdofs_
  void updRotMask_();

  /// @brief Stop a diverged run: a displacement is not finite or above DIVERGED times the model size, or a rotation is not finite
  /// @param[in] globdat  Global data container
  void checkDiverged_(const Properties &globdat) const;

  /// @name Time step size
  /// @{
  /// @brief Compute and log the highest element frequency of the rods (omegaMax_)
  /// @details Once at the start, from the undeformed rods. Springs and added masses are ignored; contact is added
  /// during the run (getContactStep_).
  /// @param[in] globdat  Global data container
  void logMaxFrequency_(const Properties &globdat);

  /// @brief Adaptive schemes: limit the step to cflFactor x stability limit
  /// @details Call after init. A fixed step and a minDTime from the input take precedence.
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  /// @param[in] limit  Stability limit of the scheme, omega dt
  void initStepCap_(const Properties &conf, const Properties &props, const Properties &globdat, const double limit);

  /// @brief Warn if a step that is fixed or set with cflFactor is above the critical step
  /// @param[in] scheme  Name of the scheme
  void warnAboveCrit_(const String &scheme) const;

  /// @brief Next step from the error estimate, within minDTime and maxDTime
  /// @param[in] error  Error of this step
  /// @param[in] accept  Whether this step is accepted
  /// @return Time step
  double getErrorStep_(const double error, const bool accept) const;

  /// @brief Longest step for the closed contacts (infinity if there is no limit, or without cflFactor)
  /// @details Stability limit with omega^2 = omega_rods^2 + the largest contact stiffness / mass of a node, from the
  /// last force evaluation. At most CONTACT_FACTOR x 2 / omega_contact: with fewer steps per hit a stiff contact creates
  /// energy, because it is noticed only at the end of a step.
  /// @param[in] globdat  Global data container
  /// @return Time step
  double getContactStep_(const Properties &globdat);

  /// @brief Shorten the current step if it is too long for the closed contacts
  /// @details commit() does this for the next step. Needed here for contacts closed at the very start (call after
  /// getStartForce_), and for those that close during a step.
  /// @param[in] globdat  Global data container
  /// @param[in] factor  The step may be this much longer than getContactStep_
  /// @return true if the step was shortened
  bool limitStep_(const Properties &globdat, const double factor = 1.);

  /// @brief Smallest step getContactStep_ may return (minDTime)
  virtual double getMinContactStep_() const;
  /// @}

  /// @brief Adams-Bashforth 2-step update
  /// @param[out] delta_y  Displacement increment
  /// @param[in] f_cur  Current force vector
  /// @param[in] f_old  Previous force vector
  inline void ABupdate(const Vector &delta_y,
                       const Vector &f_cur,
                       const Vector &f_old) const;

  /// @brief Adams-Bashforth 1-step update (explicit Euler)
  /// @param[out] delta_y  Displacement increment
  /// @param[in] f_cur  Current force vector
  inline void ABupdate(const Vector &delta_y,
                       const Vector &f_cur) const;

  /// @brief Update displacement vectors with optional SO(3) handling
  /// @details dofs_SO3: exp(y_new) = exp(delta_y) exp(y_old), with the rotation vector closest to y_old + delta_y
  /// (continuous beyond |y| = pi; in 3D not near |y| = 2 pi if the axis changes).
  /// @param[out] y_new  New displacement vector
  /// @param[in] y_old  Old displacement vector
  /// @param[in] delta_y  Displacement increment
  /// @param[in] rot  Flag for rotational DOFs
  void updateVec(const Vector &y_new,
                 const Vector &y_old,
                 const Vector &delta_y,
                 const bool rot = false);

  /// @brief Get the acceleration of a resulting force
  /// @param[out] a  Acceleration vector
  /// @param[in] cons  Constraint manager
  /// @param[in] fres  Resulting force vector
  /// @param[in] globdat  Global data container
  void getAcce(const Vector &a,
               const Ref<Constraints> &cons,
               const Vector &fres,
               const Properties &globdat);

  /// @brief LUMPED: angular acceleration of one node from its 3x3 rotation block
  /// @param[in,out] a  Acceleration vector, with the values of the fixed dofs
  /// @param[in] cons  Constraint manager
  /// @param[in] fres  Resulting force vector
  /// @param[in] inode  Node index as in rdofs_
  void solveRotBlock_(const Vector &a,
                      const Ref<Constraints> &cons,
                      const Vector &fres,
                      const idx_t inode) const;

  /// @brief Get force vector
  /// @param[out] fint  Internal force vector
  /// @param[out] fext  External force vector
  /// @param[in] globdat  Global data container
  /// @param[in] mayReuse  Reuse the internal force of the committed state if the displacements are still the same. Only for
  /// the start of a step (getStartForce_): the damping also depends on the velocity
  /// @return Resulting force vector (external - internal)
  Vector getForce(const Vector &fint,
                  const Vector &fext,
                  const Properties &globdat,
                  const bool mayReuse = false);

  /// @brief getForce at the start of the step: with the time of the committed state, t_n
  /// @details advance() has already set the time to t_n + dt; it is set back to t_n for the evaluation only.
  /// @param[out] fint  Internal force vector
  /// @param[out] fext  External force vector
  /// @param[in] globdat  Global data container
  /// @return Resulting force vector (external - internal)
  Vector getStartForce_(const Vector &fint,
                        const Vector &fext,
                        const Properties &globdat);

  /// @brief getForce at the end of the step, for a scheme whose last evaluation is at the new state
  /// @details The internal force without the gyroscopic term is kept for the commit, so that
  /// evalCommittedForce_ does not evaluate it again. The gyroscopic term is added as in getForce.
  /// @param[out] fint  Internal force vector
  /// @param[out] fext  External force vector
  /// @param[in] gyroVelo  Velocity for the gyroscopic term, stored as the state; the internal force (damping) takes the
  /// one stored before the call
  /// @param[in] globdat  Global data container
  /// @return Resulting force vector (external - internal)
  Vector getEndForce_(const Vector &fint,
                      const Vector &fext,
                      const Vector &gyroVelo,
                      const Properties &globdat);

  /// @brief RMS over all dofs of (y_pre - y_cor) / lengthScale; rotation dofs times rotationScale
  /// @details rotationScale: distance from the axis at which a rotation error counts as a displacement error
  /// (default lengthScale: rotations in rad). With rot, the dofs_SO3 are rotation vectors and their difference is
  /// the rotation between them, log(R_pre R_cor^T).
  /// @param[in] y_pre  Predicted solution
  /// @param[in] y_cor  Corrected solution
  /// @param[in] rot  Flag for rotational DOFs (displacements, not velocities)
  /// @return Quality measure
  double getQuality(const Vector &y_pre,
                    const Vector &y_cor,
                    const bool rot = false);

 protected:
  /// @name Module state
  /// @{
  bool massValid_;   ///< The mass matrix is up to date
  bool updMassStep_; ///< updateWhen held at the start of this step: schemes rebuild the mass at their stage states too
  bool massAtState_; ///< The mass was built at the state of the step end; advance() need not rebuild it
  /// @}

  /// @name Internal force at the committed state
  /// @{
  bool fintCacheValid_;  ///< True between commit and the next state change
  bool fintCacheFresh_;  ///< fintCache_ holds the force of the step end (getEndForce_), not evaluated again at commit
  Vector fintCache_;     ///< Internal force (without gyroscopic term) at the committed state
  Vector fintCacheDisp_; ///< Displacements the cached force belongs to
  Vector contactStiff_;  ///< Contact stiffness per dof (getContactStep_)
  /// @}

  /// @name Time stepping parameters
  /// @{
  double dtime_;    ///< Current time step size
  double prec_;     ///< Precision tolerance
  double minDtime_; ///< Minimum time step size
  double maxDtime_; ///< Maximum time step size
  double saftey_;   ///< Safety factor for step size control
  double incrFact_; ///< Step size increase factor
  double decrFact_; ///< Step size decrease factor
  idx_t minStepCount_; ///< Steps accepted at minDtime_ with an error above the precision (warned)
  double cflFactor_;   ///< If > 0: step (LeapFrog) or largest step (adaptive schemes) = cflFactor_ x critDtime_
  double critDtime_;   ///< Critical step of the scheme, its stability limit / omegaMax_ (0 if unknown)
  double omegaMax_;    ///< Highest element frequency of the rods (logMaxFrequency_), 0 if there is none
  double contactDtime_; ///< Step allowed by contact, infinity before the first one
  double loggedDtime_;  ///< Last step size written to the log (0: none yet)
  bool contactWarned_;  ///< minDTime held the contact step back (warned)
  double modelSize_;    ///< Diagonal of the box around all nodes, for the check for diverged runs
  /// @}

  /// @name Integration parameters
  /// @{
  MassMode mode_;    ///< Mass matrix mode
  idx_t order_;      ///< Integration order
  idx_t errorPower_; ///< The error estimate scales like dtime^errorPower_ (step control exponent 1 / errorPower_)
  double lenScale_;  ///< Characteristic length scale
  double rotScale_;  ///< A rotation error dtheta counts like a displacement error dtheta * rotScale_
  /// @}

  /// @name DOF management
  /// @{
  Ref<Function> updCond_; ///< updateWhen: when to rebuild the mass matrix (default: every step; it changes only
                          ///< with rotation dofs, whose inertia follows the rotations)
  Vector massInv_;        ///< DIAGONAL: 1/m; LUMPED: 1/m of the dofs outside the rotation blocks; CONSISTENT: as LUMPED,
                          ///< for the contact only (empty if the matrix is not sparse)
  Cubix rotMass_;         ///< LUMPED: 3x3 rotational mass block of each node (node index as in rdofs_)
  IdxVector massless_;    ///< LUMPED: dofs without mass outside the rotation blocks (must be constrained when solving)
  idx_t masslessCount_;   ///< LUMPED: number of entries of massless_
  IdxVector dofsSO3_;     ///< SO(3) DOF type indices
  IdxMatrix rdofs_;       ///< Rotational DOF mapping
  BoolVector isRotDof_;   ///< Mask of rotational DOFs (rebuilt with rdofs_)
  bool rotDofsValid_;     ///< rdofs_ and isRotDof_ match the dof space
  /// @}

  /// @name System components
  /// @{
  Ref<Model> model_;      ///< Root of the model tree
  Ref<DofSpace> dofs_;    ///< Degree of freedom space
  Ref<Constraints> cons_; ///< Constraint manager
  Ref<Solver> solver_;    ///< Linear solver
  /// @}
};

//-----------------------------------------------------------------------
//   inline definitions
//-----------------------------------------------------------------------

inline void ExplicitModule::ABupdate(const Vector &delta_y,
                                     const Vector &f_cur,
                                     const Vector &f_old) const
{
  delta_y = dtime_ / 2. * (3. * f_cur - 1. * f_old);
}

inline void ExplicitModule::ABupdate(const Vector &delta_y,
                                     const Vector &f_cur) const
{
  delta_y = dtime_ * f_cur;
}
