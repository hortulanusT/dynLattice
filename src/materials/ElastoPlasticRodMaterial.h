/**
 * @file ElastoPlasticRodMaterial.h
 * @author Til Gärtner
 * @brief Elasto-plastic rod material with yield conditions and hardening
 */

#pragma once
#include "materials/ElasticRodMaterial.h"
#include <jem/numeric/algebra/utilities.h>
#include <jem/util/Flex.h>
#include <jive/util/FuncUtils.h>

// Forward declarations
class MaterialFactory;

using jem::idx_t;
using jem::numeric::Function;
using jive::Ref;
using jive::String;
using jive::util::FuncUtils;

/// @brief Elasto-plastic rod material implementing yield conditions with isotropic and kinematic hardening
/// @see [Corresponding Paper](https://doi.org/10.1007/s00466-024-02572-3)
class ElastoPlasticRodMaterial : public ElasticRodMaterial
{
 public:
  /// @name Plasticity property identifiers
  /// @{
  static const char *TYPE_NAME;
  static const char *YIELD_PROP;       ///< Yield condition function
  static const char *YIELD_DERIV_PROP; ///< Yield condition derivatives
  static const char *YIELD_TYPE_PROP;  ///< Yield condition type (see YieldType)
  static const char *YIELD_STRENGTH_PROP; ///< Strengths c_i of the super-ellipse yield condition
  static const char *YIELD_EXPONENT_PROP; ///< Exponents p_i of the super-ellipse yield condition
  static const char *ISO_HARD_PROP;    ///< Isotropic hardening parameters
  static const char *KIN_HARD_PROP;    ///< Kinematic hardening parameters
  static const char *SUBSTEP_PROP;     ///< Size of a sub-increment in yield value (default 0.02, 0: off)
  static const char *MAX_SUBSTEP_PROP; ///< Largest number of sub-increments of one strain increment
  static const char *TANGENT_TYPE_PROP; ///< Tangent of static runs (see TangentType)
  /// @}

  /// @brief Yield condition implementations, selected by the property `yieldType`
  enum YieldType
  {
    EXPRESSION,   ///< "Expression": interpreted function `yieldCond` (default)
    SUPER_ELLIPSE ///< "SuperEllipse": native Lamé curve, see getSuperEllipse_
  };

  /// @brief Tangents of the plastic stress update for static runs, selected by the property `tangentType`
  enum TangentType
  {
    ELASTIC,   ///< "Elastic": elastic stiffness; many iterations, but robust for very large load steps (default without hardening)
    RECURSIVE, ///< "Recursive": derivative of every iteration of the stress update; only and default for SUPER_ELLIPSE
    NUMERICAL  ///< "Numerical": differences of the stress update for slightly changed strains (default for EXPRESSION with hardening)
  };

  JEM_DECLARE_CLASS(ElastoPlasticRodMaterial, ElasticRodMaterial);

  /// @brief Constructor with plasticity configuration
  /// @param[in] name  Material instance name
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified material properties
  /// @param[in] globdat  Global data container
  ElastoPlasticRodMaterial(const String &name,
                           const Properties &conf,
                           const Properties &props,
                           const Properties &globdat);

  /// @brief Factory method for plastic material creation
  /// @param[in] name  Material instance name
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified material properties
  /// @param[in] globdat  Global data container
  /// @return Reference to the created material
  static Ref<Material> makeNew(const String &name, const Properties &conf,
                               const Properties &props, const Properties &globdat);

  /// @brief Register plastic material type with factory
  static void declare();

  /// @brief Configure plasticity parameters and yield conditions
  ///
  /// @param[in] props  Properties containing configuration parameters
  /// @param[in] globdat  Global data container with simulation context
  /// @throws jem::util::PropertyException if yield function is not provided
  virtual void configure(const Properties &props, const Properties &globdat) override;

  virtual void getConfig(const Properties &conf, const Properties &globdat) const override;

  /// @brief Get hardening values from hardening parameters
  /// @param[out] hardVals  Computed hardening values
  /// @param[in] hardParams  Hardening parameters
  virtual void getHardVals(const Vector &hardVals, const Vector &hardParams) const;

  /// @brief Plastic stress update (convex cutting plane)
  /// @details The cutting plane is inaccurate for large strain increments, so these are split into
  /// n = ceil(f_trial / (substepYield |f_0|)) equal parts (Sloan 1987), f_0: yield value without stress.
  /// @param[out] stress  Calculated stress vector
  /// @param[in] strain  Input strain vector
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @param[in] inelastic  Whether to compute the inelastic stress update
  /// @see [Computational Inelasticity](https://doi.org/10.1007/b98904) Box 3.6
  virtual void getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic) override;

  /// @brief Tangent of the last getStress(), as selected by `tangentType`; elastic if the point does not yield
  virtual void getTangent(const Matrix &tangent, const idx_t &ielem, const idx_t &ip) override;

  virtual void applyDeform() override;

  virtual void rejectDeform() override;

  virtual void getTable(XTable &strain_table, const Vector &weights, const String &name, const IdxVector &items) const override;

  virtual double getDissipatedEnergy(const idx_t &ielem, const idx_t &ip) const override;

  virtual double getPotentialEnergy(const idx_t &ielem, const idx_t &ip) const override;

 protected:
  /// @brief Destroy the elasto-plastic rod material
  ~ElastoPlasticRodMaterial();

  /// @brief Value of the yield condition
  /// @param[in] args  Stresses, [isotropic hardening stress], [kinematic hardening stresses]
  double getYield_(const Vector &args) const;

  /// @brief Gradient of the yield condition with respect to args
  /// @param[out] grad  Gradient
  /// @param[in] args  The arguments of the last getYield_ (the super-ellipse reuses its powers)
  void getYieldGrad_(const Vector &grad, const Vector &args) const;

  /// @brief Stress, hardening stress and yield value for plastStrain_ and hardParams_
  /// @param[out] stress  Stress
  /// @param[in] strain  Total strain
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @return Yield value
  double evalYield_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip);

  /// @brief Cutting plane iterations to `strain` (Simo, Hughes 1998, Box 3.6), after evalYield_
  /// @details Updates plastStrain_ and hardParams_
  /// @param[in,out] stress  Stress of the elastic trial, then at the end
  /// @param[in] strain  Total strain
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @param[in,out] deltaFlow  Accumulated plastic multiplier
  /// @param[in] yieldValue  Yield value of the elastic trial
  /// @return Number of iterations
  idx_t returnMap_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, double &deltaFlow, double yieldValue);

  /// @brief Number of sub-increments of a strain increment
  /// @details 0: the step is elastic, the trial is the result
  /// @param[in] trial  Yield value of the elastic trial
  idx_t countSubsteps_(const double trial) const;

  /// @brief The stress update of getStress() once more, with a given number of sub-increments
  /// @details Starts from the last converged step and changes only the work arrays, not the state of the point
  /// @param[out] stress  Stress
  /// @param[in] strain  Total strain
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @param[in] subCount  Number of sub-increments
  /// @param[in] linearize  Also compute the derivatives dPlast_ and dHard_
  /// @param[in] sameIters  Take the numbers of iterations of the last call without this option, instead of iterating to the precision
  void repeatUpdate_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const idx_t subCount, const bool linearize, const bool sameIters);

  /// @brief Tangent K (I - dPlast_) from the derivatives of every iteration of the stress update
  /// @see [Starman, Halilovič, Vrh, Štok (2014)](https://doi.org/10.1016/j.cma.2013.12.012)
  /// @param[out] tangent  Tangent matrix
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @param[in] subCount  Number of sub-increments of the last stress update
  void getRecursiveTangent_(const Matrix &tangent, const idx_t &ielem, const idx_t &ip, const idx_t subCount);

  /// @brief Update dPlast_ and dHard_ in an iteration of returnMap_, before plastStrain_ and hardParams_ change
  /// @details Eqs. 31 and 33 of Starman et al. (2014). Not their Eq. 32, which is exact only for quadratic yield conditions
  /// @param[in] deltaFlow  Increment of the plastic multiplier in this iteration
  /// @param[in] denom  Its denominator
  void linearizeIteration_(const double deltaFlow, const double denom);

  /// @brief Tangent from forward differences of the stress update, one strain component at a time
  /// @see [Pérez-Foguet, Rodríguez-Ferran, Huerta (2000)](https://doi.org/10.1016/S0045-7825(99)00296-0)
  /// @param[out] tangent  Tangent matrix
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @param[in] subCount  Number of sub-increments of the last stress update
  void getNumericalTangent_(const Matrix &tangent, const idx_t &ielem, const idx_t &ip, const idx_t subCount);

  /// @brief Super-ellipse yield condition f = sum_i |s_i/(c_i-h_i)|^p_i - (1+h_0)
  /// @details Kinematic hardening h_i shifts the strengths c_i (Herrnböck et al., Comput. Mech. 2023,
  /// Eq. 39), isotropic hardening h_0 acts on the sum (Herrnböck et al., Comput. Mech. 2021, Eq. 47).
  double getSuperEllipse_(const Vector &args) const;

  /// @brief Gradient of the super-ellipse yield condition (zero stress derivative for |s_i| < EPS)
  /// @details Uses the powers of the last getSuperEllipse_, which must have had the same arguments
  void getSuperEllipseGrad_(const Vector &grad, const Vector &args) const;

  /// @brief Change of the super-ellipse gradient for a small change of its arguments (second derivatives times dArgs)
  /// @details Uses the powers of the last getSuperEllipse_, which must have had the same arguments
  void getSuperEllipseGradChange_(const Vector &dGrad, const Vector &args, const Vector &dArgs) const;

 protected:
  /// @name Plasticity algorithm components
  /// @{
  Ref<Function> yieldCond_;         ///< Yield condition function
  FuncUtils::FuncArray yieldDeriv_; ///< Derivatives of yield condition
  idx_t maxIter_;                   ///< Max iterations for stress update
  double precision_;                ///< Largest yield value after the stress update, relative to the one without stress
  double yieldTol_;                 ///< The same in the unit of the yield condition
  double substepYield_;             ///< Largest trial yield value of a sub-increment, relative to the one without stress (0: none)
  double substepSize_;              ///< The same in the unit of the yield condition
  idx_t maxSubsteps_;               ///< Cap of the number of sub-increments
  YieldType yieldType_;             ///< Selected yield condition implementation
  TangentType tangentType_;         ///< Selected tangent of static runs
  bool isoHard_;                    ///< Isotropic hardening stress is a yield function argument
  bool kinHard_;                    ///< Kinematic hardening stresses are yield function arguments
  Vector yieldStrength_;            ///< Strengths c_i of the super-ellipse yield condition
  Vector yieldExponent_;            ///< Exponents p_i of the super-ellipse yield condition
  /// @}

  /// @name Function argument organization
  /// @{
  idx_t dofCount_; ///< Degrees of freedom in stress/strain vectors
  idx_t argCount_; ///< Total arguments to yield condition
  /// @}

  /// @name Hardening and plastic state
  /// @{
  Matrix materialH_; ///< Hardening matrix

  Cubix oldHardParams_;  ///< Hardening parameters from last converged step
  Cubix currHardParams_; ///< Current hardening parameters

  Cubix oldPlastStrains_;  ///< Plastic strains from last converged step
  Cubix currPlastStrains_; ///< Current plastic strains

  Cubix oldStresses_; ///< Elastic stresses from last converged step (set in applyDeform)

  /// @name Work arrays of getStress
  /// Created once in configure and overwritten in every call, so that getStress
  /// does not have to create new arrays for every integration point
  /// (see the note in utils/helpers.h). Not thread safe.
  /// @{
  Vector plastStrain_;   ///< Plastic strain iterate
  Vector hardParams_;    ///< Hardening parameter iterate
  Vector elasticStrain_; ///< Elastic strain
  Vector yieldArgs_;     ///< Arguments of the yield condition
  Vector hardStress_;    ///< Hardening stresses (part of yieldArgs_)
  Vector yieldGrad_;     ///< Gradient of the yield condition
  Vector stressGrad_;    ///< Its derivatives by the stresses (part of yieldGrad_)
  Vector hardGrad_;      ///< Its derivatives by the hardening stresses (part of yieldGrad_)
  Vector stiffGrad_;     ///< Stiffness times stressGrad_
  Vector hardStiffGrad_; ///< Hardening matrix times hardGrad_
  Vector subStrain_;     ///< Strain at the end of a sub-increment
  Vector subStrainOld_;  ///< Committed strain (start of the first sub-increment)
  Vector subStress_;     ///< Stress at the start of a sub-increment
  Vector subPlast_;      ///< Plastic strain at the start of a sub-increment
  Vector tangStrain_;    ///< Strain of the tangent
  Vector tangStress_;    ///< Stress of the tangent
  Vector pertStrain_;    ///< Slightly changed strain
  Vector pertStress_;    ///< Its stress
  double linFraction_;   ///< Part of the strain increment applied so far, for linearizeIteration_ (0: not called)
  idx_t fixedIter_;      ///< Number of iterations of returnMap_ (-1: until the precision is reached)
  jem::util::Flex<idx_t> subIters_; ///< Number of iterations of each sub-increment, see repeatUpdate_
  Matrix dPlast_;        ///< Derivative of plastStrain_ by the strain
  Matrix dHard_;         ///< Derivative of hardParams_ by the strain
  Vector denomGrad_;     ///< Derivative of the denominator by yieldGrad_
  Vector dElastic_;      ///< Change of the elastic strain for one strain component
  Vector dArgs_;         ///< Change of yieldArgs_ for one strain component
  Vector dGrad_;         ///< Change of yieldGrad_ for one strain component
  /// Powers |s_i/d_i|^p_i of the last getSuperEllipse_ (read by getSuperEllipseGrad_)
  mutable Vector yieldPow_;
  /// @}

  Matrix currDeltaFlow_;    ///< Current plastic flow increment
  Matrix currDissipation_;  ///< Current dissipated energy increment (trapezoid over every sub-increment)
  Matrix energyDiss_;    ///< Dissipated energy storage
  /// @}
};
