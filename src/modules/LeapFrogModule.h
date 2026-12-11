/**
 * @file LeapFrogModule.h
 * @author Til Gärtner
 * @brief Leap-frog time integration algorithm for explicit dynamics
 *
 * Leap-frog in its velocity-Verlet form, without error control.
 */
#pragma once

#include "modules/ExplicitModule.h"

/// @brief Module for leap-frog time integration
/// @details Velocity-Verlet form (u, v, a all at t_n), second order, one force evaluation per step:
/// - kick: v_{n+1/2} = v_n + dt/2 a_n
/// - drift: u_{n+1} = u_n + dt v_{n+1/2} (rotations: exp(dt w_{n+1/2}) exp(u_n))
/// - force: a_{n+1} at u_{n+1}, t_{n+1}
/// - kick: v_{n+1} = v_{n+1/2} + dt/2 a_{n+1}
///
/// The time step:
/// - `cflFactor` set: cflFactor x critical step, shorter while contacts are closed
/// - only `deltaTime` set: constant, deltaTime
/// - neither: as with cflFactor = 0.8
/// @see [Leap-frog integration](https://en.wikipedia.org/wiki/Leapfrog_integration)
class LeapFrogModule : public ExplicitModule
{
 public:
  JEM_DECLARE_CLASS(LeapFrogModule, ExplicitModule);

  /// @name Property identifiers
  /// @{
  static const char *TYPE_NAME;    ///< Module type name
  static const double REDO_FACTOR; ///< A step this much longer than the contacts allow is taken again
  /// @}

  /// @brief Constructor
  /// @param[in] name  Module name (default: "leapFrog")
  explicit LeapFrogModule(const String &name = "leapFrog");

  /// @brief Solve using leap-frog integration scheme
  /// @param[out] info  Solver information (output)
  /// @param[in] globdat  Global data container
  /// @details One step kick-drift-kick, see the class description. If a contact closes that makes the step more than
  /// REDO_FACTOR too long, the step is taken again with the shorter one.
  virtual void solve(const Properties &info, const Properties &globdat) override;

  /// @brief Initialise as ExplicitModule, then set the step from cflFactor
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  /// @return Module status
  virtual Status init(const Properties &conf, const Properties &props, const Properties &globdat) override;

  /// @brief Configure as ExplicitModule without step size control
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  virtual void configure(const Properties &props, const Properties &globdat) override;

  /// @brief Cancel as ExplicitModule; the acceleration is evaluated again at the restored state
  /// @param[in] globdat  Global data container
  virtual void cancel(const Properties &globdat) override;

  /// @brief Factory method for creating new LeapFrogModule instances
  /// @param[in] name  Module name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified module properties
  /// @param[in] globdat  Global data container
  /// @return Reference to new LeapFrogModule instance
  static Ref<Module> makeNew(const String &name, const Properties &conf,
                             const Properties &props, const Properties &globdat);

  /// @brief Register LeapFrogModule type with ModuleFactory
  static void declare();

 protected:
  /// @brief Protected destructor
  virtual ~LeapFrogModule();

 private:
  /// @brief minDTime of the input
  virtual double getMinContactStep_() const override;

  /// @brief The stored acceleration no longer belongs to the state (dof space changed)
  void invalidateAcce_();

  /// @brief Set the step to cflFactor x critical step, within minDTime and maxDTime
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] globdat  Global data container
  void setCflStep_(const Properties &conf, const Properties &globdat);

  bool accValid_;      ///< The stored acceleration is a_n of the current state
  double cflMinDtime_; ///< Lower bound of the cflFactor step (minDTime)
  double cflMaxDtime_; ///< Upper bound of the cflFactor step (maxDTime)
};
