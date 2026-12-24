/**
 * @file Material.h
 * @author Til Gärtner
 * @brief Material class for representing different materials in the simulation.
 *
 */
#pragma once

#include <jem/base/Array.h>
#include <jem/base/NamedObject.h>
#include <jem/util/Properties.h>
#include <jive/Array.h>
#include <jive/util/XTable.h>

using jem::NamedObject;
using jem::util::Properties;
using jive::idx_t;
using jive::IdxVector;
using jive::Matrix;
using jive::String;
using jive::Vector;
using jive::util::XTable;

/// @brief Abstract base class for material models.
///
/// Defines interface for material behavior including stress-strain relationships,
/// stiffness matrices, and energy calculations. Materials are created via
/// MaterialFactory and support multiple integration points per element.
///
/// @section Material Hierarchy
/// - ElasticRodMaterial: Linear elastic material
/// - ElastoPlasticRodMaterial: Elasto-plastic with hardening
///
/// @author Til Gärtner
/// @see ElasticRodMaterial, ElastoPlasticRodMaterial, MaterialFactory
class Material : public NamedObject
{
 public:
  JEM_DECLARE_CLASS(Material, NamedObject);

  /// Property name for verbosity level control
  const static char *VERBOSITY_PROP;

  /// @brief Constructs a new Material object.
  ///
  /// @param[in] name  Material instance name for identification
  /// @param[out] conf  Configuration properties container for output
  /// @param[in] props  Input properties for material parameters
  /// @param[in] globdat  Global data container for simulation state
  Material(const String &name,
           const Properties &conf,
           const Properties &props,
           const Properties &globdat);

  /// @brief Configure the material with given properties.
  ///
  /// @param[in] props  Properties containing configuration parameters
  /// @param[in] globdat  Global data container with simulation context
  /// @throws Derived classes may throw exceptions for invalid parameters
  virtual void configure(const Properties &props, const Properties &globdat);

  /// @brief Retrieve current material configuration.
  ///
  /// @param[out] conf  Properties object to store configuration in
  /// @param[in] globdat  Global data container with simulation context
  virtual void getConfig(const Properties &conf, const Properties &globdat) const;

  /// @brief Compute stress vector from strain vector.
  ///
  /// Fundamental constitutive relationship defining material response to deformation.
  /// All derived material classes must implement this method.
  ///
  /// @param[out] stress  Computed stress vector at current state
  /// @param[in] strain  Input strain vector for stress computation
  ///
  /// @note For rod elements: 6-dimensional vectors (axial, shear, bending, torsion)
  virtual void getStress(const Vector &stress, const Vector &strain) = 0;

  /// @brief Compute stress with element and integration point context.
  ///
  /// @param[out] stress  Computed stress vector
  /// @param[in] strain  Input strain vector
  /// @param[in] ielem  Element index for state tracking
  /// @param[in] ip  Integration point index
  /// @param[in] inelastic  Enable inelastic behavior (default: true)
  ///
  /// @note Default delegates to getStress(stress, strain)
  /// ElastoPlasticRodMaterial overrides for plastic state management
  virtual inline void getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic = true);

  /// @name Rate dependence, explicit runs only. The defaults: none
  /// A new law overrides these functions; the rod model gives the strain rate and needs no change.
  /// @{

  /// @brief Get the element lengths, once at the start of the run
  /// @param[in] lengths  Length per element
  virtual inline void setElemLengths(const Vector &lengths);

  /// @brief Largest ratio of viscous to elastic stiffness [s]: switches the damping on and shortens the time step
  /// @param[in] ielem  Element index
  virtual inline double getDampingTime(const idx_t &ielem) const;

  /// @brief Add the viscous stress to that of getStress(), only called if getDampingTime() is positive
  /// @param[in,out] stress  Stress vector
  /// @param[in] strainRate  Rate of the strain vector
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual inline void addViscousStress(const Vector &stress, const Vector &strainRate, const idx_t &ielem, const idx_t &ip);

  /// @brief Power lost in the last addViscousStress(), per length
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual inline double getViscousPower(const idx_t &ielem, const idx_t &ip) const;
  /// @}

  /// @brief Get the material stiffness matrix.
  ///
  /// Computes the material stiffness matrix relating stress to strain.
  /// This matrix represents the tangent modulus of the material at the current state.
  ///
  /// @returns Material stiffness matrix
  virtual Matrix getMaterialStiff() const = 0;

  /// @brief Get the material stiffness matrix for specific element and integration point.
  ///
  /// Enhanced version that allows state-dependent stiffness computation.
  ///
  /// @param[in] ielem  Element index for state tracking
  /// @param[in] ip  Integration point index within the element
  /// @returns Material stiffness matrix for the specified location
  ///
  /// @note Default implementation delegates to getMaterialStiff()
  virtual inline Matrix getMaterialStiff(const idx_t &ielem, const idx_t &ip) const;

  /// @brief Write the material stiffness matrix into an existing matrix (no allocation, for hot code)
  /// @param[out] stiff  Material stiffness matrix, overwritten
  /// @note Default implementation copies getMaterialStiff()
  virtual inline void getMaterialStiff(const Matrix &stiff) const;

  /// @brief Write the material stiffness matrix for an element and integration point into an existing matrix
  /// @param[out] stiff  Material stiffness matrix, overwritten
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @note Default implementation copies getMaterialStiff(ielem, ip)
  virtual inline void getMaterialStiff(const Matrix &stiff, const idx_t &ielem, const idx_t &ip) const;

  /// @brief Get the material mass matrix per unit length.
  ///
  /// Computes the material mass density matrix used in dynamic analysis.
  /// The translational part of the mass matrix is typically diagonal with density values.
  ///
  /// @returns Mass matrix per unit length
  virtual Matrix getMaterialMass() const = 0;

  /// @brief Get the material mass matrix for specific element and integration point.
  ///
  /// Enhanced version for element-specific mass computation.
  ///
  /// @param[in] ielem  Element index for potential state tracking
  /// @param[in] ip  Integration point index within the element
  /// @returns Material mass matrix for the specified location
  virtual inline Matrix getMaterialMass(const idx_t &ielem, const idx_t &ip) const;

  /// @brief Write the material mass matrix per unit length into an existing matrix (no allocation, for hot code)
  /// @param[out] mass  Material mass matrix, overwritten
  /// @note Default implementation copies getMaterialMass()
  virtual inline void getMaterialMass(const Matrix &mass) const;

  /// @brief Write the material mass matrix for an element and integration point into an existing matrix
  /// @param[out] mass  Material mass matrix, overwritten
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  /// @note Default implementation copies getMaterialMass(ielem, ip)
  virtual inline void getMaterialMass(const Matrix &mass, const idx_t &ielem, const idx_t &ip) const;

  /// @brief Get the lumped mass matrix for a given element length.
  ///
  /// Computes a lumped (diagonal) mass matrix for the given element length.
  ///
  /// @param[in] l  Element length
  /// @returns Lumped mass matrix for the element
  virtual Matrix getLumpedMass(const double l) const;

  /// @brief Get the lumped mass matrix for specific element and length.
  ///
  /// Element-specific version of lumped mass computation.
  ///
  /// @param[in] l  Element length
  /// @param[in] ielem  Element index for potential customization
  /// @returns Lumped mass matrix for the specified element
  virtual inline Matrix getLumpedMass(const double l, const idx_t &ielem) const;

  /// @brief Apply computed deformation to the material state.
  ///
  /// This method commits the current deformation state to the material's internal
  /// variables. It's typically called at the end of a successful load step to
  /// update the material's permanent state.
  virtual void applyDeform() = 0;

  /// @brief Reject the current deformation and revert to previous state.
  ///
  /// This method reverts the material to its state before the current load step.
  /// It's called when a load step fails to converge or needs to be repeated.
  virtual void rejectDeform() = 0;

  /// @brief Populate strain table with material-specific data.
  ///
  /// This method fills an XTable with strain-related data for output or
  /// post-processing purposes. The specific data depends on the material type.
  ///
  /// @param[out] strain_table  Output table to populate with strain data
  /// @param[in,out] weights  Weight vector for data averaging or integration
  /// @param[in] name  Name identifier for the table data
  /// @param[in] items  Index vector specifying which items to include
  virtual void getTable(XTable &strain_table, const Vector &weights, const String &name, const IdxVector &items) const = 0;

  /// @brief Get the dissipated energy at a specific integration point.
  ///
  /// Computes the energy dissipated through inelastic processes at the
  /// specified element and integration point location.
  ///
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index within the element
  /// @returns Total dissipated energy at the specified location
  /// @note Contract: must return the value of the last committed state, i.e. it has
  ///       to be stored in applyDeform(). SpecialCosseratRodModel::getEnergies_ reads
  ///       it right after applyDeform() without re-evaluating strains/stresses.
  virtual double getDissipatedEnergy(const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Get the potential energy at a specific integration point.
  ///
  /// Computes the stored elastic energy at the specified element and
  /// integration point location.
  ///
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index within the element
  /// @returns Elastic potential energy at the specified location
  /// @note Contract: must return the value of the last committed state, i.e. it has
  ///       to be stored in applyDeform(). SpecialCosseratRodModel::getEnergies_ reads
  ///       it right after applyDeform() without re-evaluating strains/stresses.
  /// @note 0 for purely elastic materials
  virtual double getPotentialEnergy(const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Get the hardening potential energy at a specific integration point.
  ///
  /// Computes the energy stored in hardening variables for plasticity models.
  /// This represents the energy associated with the evolution of the yield surface.
  ///
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index within the element
  /// @returns Hardening potential energy at the specified location
  virtual double getHardeningPotential(const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Get the context string for error reporting and debugging.
  ///
  /// @returns Context string identifying this material instance
  /// @note 0 for purely elastic materials
  virtual String getContext() const override;

 protected:
  /// @brief Destroy the Material object
  ///
  /// Virtual destructor ensures proper cleanup of derived classes.
  /// Each material type can clean up its specific resources.
  virtual ~Material();

  /// @brief Verbosity level for material output and debugging
  idx_t verbosity_;
};

/// @brief Default element-specific stress computation
void Material::getStress(const Vector &stress, const Vector &strain, const idx_t &, const idx_t &, const bool)
{
  getStress(stress, strain);
}

/// @brief Default element-specific stiffness matrix
Matrix Material::getMaterialStiff(const idx_t &, const idx_t &) const
{
  return getMaterialStiff();
}

/// @brief Default stiffness matrix in output form
void Material::getMaterialStiff(const Matrix &stiff) const
{
  stiff = getMaterialStiff();
}

/// @brief Default element-specific stiffness matrix in output form
void Material::getMaterialStiff(const Matrix &stiff, const idx_t &ielem, const idx_t &ip) const
{
  stiff = getMaterialStiff(ielem, ip);
}

/// @brief Default: lengths not needed
void Material::setElemLengths(const Vector &)
{
}

/// @brief Default: no damping
double Material::getDampingTime(const idx_t &) const
{
  return 0.;
}

/// @brief Default: no viscous stress
void Material::addViscousStress(const Vector &, const Vector &, const idx_t &, const idx_t &)
{
}

/// @brief Default: no loss
double Material::getViscousPower(const idx_t &, const idx_t &) const
{
  return 0.;
}

/// @brief Default element-specific mass matrix
Matrix Material::getMaterialMass(const idx_t &, const idx_t &) const
{
  return getMaterialMass();
}

/// @brief Default mass matrix in output form
void Material::getMaterialMass(const Matrix &mass) const
{
  mass = getMaterialMass();
}

/// @brief Default element-specific mass matrix in output form
void Material::getMaterialMass(const Matrix &mass, const idx_t &ielem, const idx_t &ip) const
{
  mass = getMaterialMass(ielem, ip);
}

/// @brief Default element-specific lumped mass
Matrix Material::getLumpedMass(const double l, const idx_t &) const
{
  return getLumpedMass(l);
}
