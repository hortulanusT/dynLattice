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
/// - ElasticRodMaterial: Linear elastic rod
/// - ElastoPlasticRodMaterial: Elasto-plastic with hardening
/// - SolidMaterial: Base of the solids
///   - ElasticSolidMaterial: Small-strain linear elastic solid
///   - HyperelasticSolidMaterial: Base of the finite-strain solids
///     (SaintVenantKirchhoffSolidMaterial, NeoHookeanSolidMaterial)
///
/// Rods and small-strain solids take a strain Vector, finite-strain solids take
/// the deformation gradient F as Matrix. Calling a material with the form it
/// does not support throws an exception.
///
/// @author Til Gärtner
/// @see ElasticRodMaterial, ElastoPlasticRodMaterial, ElasticSolidMaterial, HyperelasticSolidMaterial, MaterialFactory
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

  /// @brief Compute the stress of an integration point.
  ///
  /// Fundamental constitutive relationship defining material response to deformation.
  ///
  /// @param[out] stress  Computed stress vector
  /// @param[in] strain  Input strain vector
  /// @param[in] ielem  Element index for state tracking
  /// @param[in] ip  Integration point index
  /// @param[in] inelastic  Enable inelastic behavior
  ///
  /// @note Rods: 6 generalized components (shear, axial, bending, torsion).
  ///       Solids: 6 Voigt components (xx, yy, zz, yz, xz, xy).
  virtual void getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic) = 0;

  /// @brief Compute the first Piola-Kirchhoff stress from the deformation gradient. The default throws.
  /// @param[out] stress  First Piola-Kirchhoff stress P (3x3)
  /// @param[in] F  Deformation gradient (3x3)
  /// @param[in] ielem  Element index for state tracking
  /// @param[in] ip  Integration point index
  /// @param[in] inelastic  Enable inelastic behavior
  virtual void getStress(const Matrix &stress, const Matrix &F, const idx_t &ielem, const idx_t &ip, const bool inelastic);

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

  /// @brief Get the elastic stiffness matrix of the section, without the edge factor.
  /// @returns Material stiffness matrix
  virtual Matrix getMaterialStiff() const = 0;

  /// @brief Write the elastic stiffness matrix of an integration point into an existing matrix (no allocation, for hot code)
  /// @param[out] stiff  Material stiffness matrix, overwritten
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual void getMaterialStiff(const Matrix &stiff, const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Write the tangent dP/dF for a deformation gradient into an existing matrix. The default throws.
  /// @param[out] stiff  Tangent (9x9), overwritten: stiff(i + 3 J, k + 3 L) = dP_iJ / dF_kL
  /// @param[in] F  Deformation gradient (3x3)
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual void getMaterialStiff(const Matrix &stiff, const Matrix &F, const idx_t &ielem, const idx_t &ip) const;

  /// @brief Derivative of the stress of the last getStress() by the strain, for the tangent stiffness of static runs
  /// @details The default is the elastic stiffness.
  /// @param[out] tangent  Tangent matrix, overwritten
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual inline void getTangent(const Matrix &tangent, const idx_t &ielem, const idx_t &ip);

  /// @brief Write the mass matrix per unit length (rods) or volume (solids) of an integration point into an existing matrix
  /// @param[out] mass  Material mass matrix, overwritten
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  virtual void getMaterialMass(const Matrix &mass, const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Get the mass matrix of a piece of an element, lumped into one point.
  /// @param[in] l  Length of the piece, for solids its volume
  /// @param[in] ielem  Element index
  /// @returns Mass matrix per unit length (solids: volume) times l
  virtual Matrix getLumpedMass(const double l, const idx_t &ielem) const = 0;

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
  /// @returns Total dissipated energy at the specified location (0 for purely elastic materials)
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
  virtual double getPotentialEnergy(const idx_t &ielem, const idx_t &ip) const = 0;

  /// @brief Get the context string for error reporting and debugging.
  ///
  /// @returns Context string identifying this material instance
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

/// @brief Default: elastic
void Material::getTangent(const Matrix &tangent, const idx_t &ielem, const idx_t &ip)
{
  getMaterialStiff(tangent, ielem, ip);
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
