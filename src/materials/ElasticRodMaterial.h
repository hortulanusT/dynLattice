/**
 * @file ElasticRodMaterial.h
 * @author Til Gärtner
 * @brief Linear elastic rod material implementation with cross-sectional properties
 */

#pragma once
#include "materials/Material.h"
#include <jem/base/Float.h>
#include <jem/numeric/algebra/MatmulChain.h>
#include <jem/numeric/utilities.h>

// Forward declarations
class MaterialFactory;

using jem::idx_t;
using jive::Cubix;
using jive::Ref;
using jive::String;

/// @brief Linear elastic rod material with configurable cross-sectional properties
class ElasticRodMaterial : public Material
{
 public:
  /// @name Material type and property identifiers
  /// @{
  static const char *TYPE_NAME;
  static const char *STIFF_PREFIX;   ///< Prefix for direct stiffness-matrix input
  static const char *YOUNGS_MODULUS; ///< Young's modulus property key
  static const char *SHEAR_MODULUS;  ///< Shear modulus property key
  static const char *POISSON_RATIO;  ///< Poisson's ratio property key
  static const char *AREA;           ///< Cross-sectional area property key
  static const char *DENSITY;        ///< Material density property key
  static const char *DAMPING_TIME;   ///< Damping time of the material [s] property key
  static const char *BULK_VISCOSITY; ///< Numerical damping, fraction of critical in the highest axial mode of an element, property key
  static const char *AREA_MOMENT;    ///< Area moment of inertia property key
  static const char *SHEAR_FACTOR;   ///< Shear correction factor property key
  static const char *POLAR_MOMENT;   ///< Polar moment of inertia property key
  static const char *CROSS_SECTION;  ///< Cross-section type property key (e.g., "square", "circle" "rectangle")
  static const char *RADIUS;         ///< Radius for circular sections property key
  static const char *SIDE_LENGTH;    ///< Side lengths for rectangular sections property key
  /// @}
  /// @name Element and edge properties
  /// @{
  static const char *N_ELEM;      ///< Number of elements property key
  static const char *EDGE_FACTOR; ///< Edge factor f property key: edge elements get stiffness blocks scaled by f^2, f^3, f^4 and mass blocks by (2-f)^2, (2-f)^3, (2-f)^4
  static const char *EDGE_ELEMS;  ///< Number of edge elements property key
  /// @}

  JEM_DECLARE_CLASS(ElasticRodMaterial, Material);

  /// @brief Constructor with configuration and global data
  /// @param[in] name  Material instance name
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified material properties
  /// @param[in] globdat  Global data container
  ElasticRodMaterial(const String &name,
                     const Properties &conf,
                     const Properties &props,
                     const Properties &globdat);

  /// @brief Factory method for material creation
  /// @param[in] name  Material instance name
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified material properties
  /// @param[in] globdat  Global data container
  /// @return Reference to the created material
  static Ref<Material> makeNew(const String &name, const Properties &conf,
                               const Properties &props, const Properties &globdat);

  /// @brief Register material type with factory
  static void declare();

  /// @brief Configure material properties including cross-sectional geometry
  ///
  /// @param[in] props  Properties containing configuration parameters
  /// @param[in] globdat  Global data container with simulation context
  /// @throws jem::IllegalInputException if negative material properties are provided
  virtual void configure(const Properties &props, const Properties &globdat) override;

  virtual void getConfig(const Properties &conf, const Properties &globdat) const override;

  virtual Matrix getMaterialStiff() const override;

  virtual Matrix getMaterialStiff(const idx_t &ielem, const idx_t &ip) const override;

  virtual void getMaterialStiff(const Matrix &stiff) const override;

  virtual void getMaterialStiff(const Matrix &stiff, const idx_t &ielem, const idx_t &ip) const override;

  virtual Matrix getMaterialMass() const override;

  virtual Matrix getMaterialMass(const idx_t &ielem, const idx_t &ip) const override;

  virtual void getMaterialMass(const Matrix &mass) const override;

  virtual void getMaterialMass(const Matrix &mass, const idx_t &ielem, const idx_t &ip) const override;

  virtual Matrix getLumpedMass(const double l) const override;

  virtual Matrix getLumpedMass(const double l, const idx_t &ielem) const override;

  virtual void getStress(const Vector &stress, const Vector &strain) override;

  virtual void getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic = false) override;

  virtual void setElemLengths(const Vector &lengths) override;

  /// @brief tau = dampingTime + bulkViscosity l / c, with the axial wave speed c (without the edge factor)
  virtual double getDampingTime(const idx_t &ielem) const override;

  /// @brief Kelvin-Voigt damping tau C dE/dt with the elastic stiffness C
  virtual void addViscousStress(const Vector &stress, const Vector &strainRate, const idx_t &ielem, const idx_t &ip) override;

  virtual double getViscousPower(const idx_t &ielem, const idx_t &ip) const override;

  virtual void getTable(XTable &strain_table, const Vector &weights, const String &name, const IdxVector &items) const override;

  virtual void applyDeform() override;

  virtual void rejectDeform() override;

  virtual double getDissipatedEnergy(const idx_t &ielem, const idx_t &ip) const override;

  virtual double getPotentialEnergy(const idx_t &ielem, const idx_t &ip) const override;

  virtual double getHardeningPotential(const idx_t &ielem, const idx_t &ip) const override;

 protected:
  /// @brief Destroy the elastic rod material
  ~ElasticRodMaterial();

 protected:
  /// @brief Calculate material stiffness matrix
  void calcMaterialStiff_();
  /// @brief Calculate material mass matrix
  void calcMaterialMass_();

  /// @brief Elastic stress of an integration point (stiffer in the edge elements)
  /// @param[out] stress  Stress
  /// @param[in] strain  Elastic strain
  /// @param[in] ielem  Element index
  /// @param[in] ip  Integration point index
  void calcElasticStress_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip);

  /// @brief y = K x for a diagonal stiffness (without edge factor)
  void mulDiagStiff_(const Vector &y, const Vector &x) const;

  /// @brief Whether the edge factor applies to this element (it is not 1 and the element is one of the edge elements)
  bool isEdgeElem_(const idx_t &ielem) const
  {
    return jem::numeric::abs(edgeFact_ - 1.0) >= jem::Float::EPSILON && (ielem < edgeElems_ || ielem > nElem_ - edgeElems_ - 1);
  }

  /// @name Material properties
  /// @{
  double young_;      ///< Young's modulus
  double shearMod_;   ///< Shear modulus
  double shearParam_; ///< Shear parameter

  double edgeFact_; ///< Edge factor for lattice materials
  idx_t edgeElems_; ///< Number of edge elements
  idx_t nElem_;     ///< Total number of elements

  double area_;        ///< Cross-sectional area
  Vector areaMoment_;  ///< Area moments of inertia
  double polarMoment_; ///< Polar moment of inertia

  String crossSection_; ///< Cross-section type identifier
  double radius_;       ///< Radius for circular sections
  Vector sideLength_;   ///< Side lengths for rectangular sections

  double density_; ///< Material density

  double dampTime_; ///< Damping time of the material [s]
  double bulkVisc_; ///< Numerical damping, fraction of critical in the highest axial mode of an element
  Vector elemLengths_; ///< Element lengths
  /// @}

  /// @name Computed matrices and state
  /// @{
  Matrix materialK_; ///< Material stiffness matrix
  bool diagStiff_;   ///< Whether materialK_ is diagonal: stresses then use materialK_, not getMaterialStiff
  Matrix materialM_; ///< Material mass matrix

  Cubix oldStrains_;  ///< Strains from last converged step
  Cubix currStrains_; ///< Strains from current iteration
  Matrix energyPot_;  ///< Potential energy storage
  Matrix viscPower_;  ///< Power lost in the damping, per length

  /// Matrix-vector products without creating new arrays; the result is valid
  /// until the next call (see the note in utils/helpers.h)
  jem::numeric::MatmulChain<double, 1> matvec_;
  Matrix stiffWork_; ///< Work array for the stiffness in getStress and applyDeform

  String rodName_; ///< Material instance name
  /// @}
};
