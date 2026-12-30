/**
 * @file ElasticSolidMaterial.cpp
 * @author Til Gärtner
 * @brief Implementation of the small-strain linear elastic solid
 */
#include "materials/ElasticSolidMaterial.h"

#include "materials/MaterialFactory.h"

#include <jem/base/ClassTemplate.h>
#include <jem/numeric/algebra/utilities.h>

using jem::newInstance;
using jem::numeric::dotProduct;

JEM_DEFINE_CLASS(ElasticSolidMaterial);

const char *ElasticSolidMaterial::TYPE_NAME = "ElasticSolid";

ElasticSolidMaterial::ElasticSolidMaterial(const String &name,
                                           const Properties &conf,
                                           const Properties &props,
                                           const Properties &globdat) : Super(name, conf, props, globdat)
{
  configure(props, globdat);
  getConfig(conf, globdat);
}

ElasticSolidMaterial::~ElasticSolidMaterial()
{
}

void ElasticSolidMaterial::configure(const Properties &props, const Properties &globdat)
{
  Super::configure(props, globdat);

  materialK_.ref(readStiffness_(props, globdat));
}

void ElasticSolidMaterial::getConfig(const Properties &conf, const Properties &globdat) const
{
  Super::getConfig(conf, globdat);

  writeStiffness_(conf, materialK_);
}

void ElasticSolidMaterial::getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool)
{
  // the product is in the array of matvec_: stress may be the same array as strain
  const Vector sigma = matvec_.matmul(materialK_, strain);
  currEnergy_(ip, ielem) = 0.5 * dotProduct(strain, sigma);
  stress = sigma;
}

Matrix ElasticSolidMaterial::getMaterialStiff() const
{
  return materialK_.clone();
}

void ElasticSolidMaterial::getMaterialStiff(const Matrix &stiff, const idx_t &, const idx_t &) const
{
  stiff = materialK_;
}

Ref<Material> ElasticSolidMaterial::makeNew(const String &name, const Properties &conf,
                                            const Properties &props, const Properties &globdat)
{
  return newInstance<ElasticSolidMaterial>(name, conf, props, globdat);
}

void ElasticSolidMaterial::declare()
{
  MaterialFactory::declare(TYPE_NAME, &makeNew);
  MaterialFactory::declare(CLASS_NAME, &makeNew);
}
