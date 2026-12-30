/**
 * @file ElasticSolidMaterial.h
 * @author Til Gärtner
 * @brief Small-strain linear elastic solid (isotropic, transversely isotropic, orthotropic)
 */

#pragma once
#include "materials/SolidMaterial.h"

#include <jem/numeric/algebra/MatmulChain.h>

/// @brief Small-strain linear elastic 3D solid.
///
/// Strain and stress are Voigt vectors (xx, yy, zz, yz, xz, xy) with engineering
/// shear strains. The stiffness input is described in SolidMaterial::readStiffness_().
///
/// @see SolidMaterial, SaintVenantKirchhoffSolidMaterial
class ElasticSolidMaterial : public SolidMaterial
{
 public:
  static const char *TYPE_NAME;

  JEM_DECLARE_CLASS(ElasticSolidMaterial, SolidMaterial);

  ElasticSolidMaterial(const String &name,
                       const Properties &conf,
                       const Properties &props,
                       const Properties &globdat);

  static Ref<Material> makeNew(const String &name, const Properties &conf,
                               const Properties &props, const Properties &globdat);

  static void declare();

  virtual void configure(const Properties &props, const Properties &globdat) override;

  virtual void getConfig(const Properties &conf, const Properties &globdat) const override;

  using Material::getMaterialStiff;
  using Material::getStress;

  virtual void getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic) override;

  virtual Matrix getMaterialStiff() const override;

  virtual void getMaterialStiff(const Matrix &stiff, const idx_t &ielem, const idx_t &ip) const override;

 protected:
  ~ElasticSolidMaterial();

  Matrix materialK_; ///< Voigt stiffness matrix (6x6)

  /// Matrix-vector product without creating a new array (see the note in utils/helpers.h)
  jem::numeric::MatmulChain<double, 1> matvec_;
};
