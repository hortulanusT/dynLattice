/**
 * @file ElastoPlasticRodMaterial.cpp
 * @author Til Gärtner
 * @brief Implementation of elasto-plastic rod material with yield conditions and hardening
 */
#include "materials/ElastoPlasticRodMaterial.h"

#include "materials/MaterialFactory.h"
#include "utils/helpers.h"
#include "utils/testing.h"

#include <jem/base/ArithmeticException.h>
#include <jem/base/Float.h>
#include <jem/base/ClassTemplate.h>
#include <jem/util/PropertyException.h>
#include <jem/util/StringUtils.h>

#include <jive/implict/Names.h>
#include <jive/util/DofSpace.h>
#include <jive/util/ObjectConverter.h>
#include <jive/util/utilities.h>

using jem::newInstance;
using jem::numeric::dotProduct;
using jive::Cubix;
using jive::Ref;
using jive::Vector;

JEM_DEFINE_CLASS(ElastoPlasticRodMaterial);

const char *ElastoPlasticRodMaterial::TYPE_NAME = "ElastoPlasticRod";
const char *ElastoPlasticRodMaterial::YIELD_PROP = "yieldCond";
const char *ElastoPlasticRodMaterial::YIELD_DERIV_PROP = "yieldDeriv";
const char *ElastoPlasticRodMaterial::YIELD_TYPE_PROP = "yieldType";
const char *ElastoPlasticRodMaterial::YIELD_STRENGTH_PROP = "yieldStrength";
const char *ElastoPlasticRodMaterial::YIELD_EXPONENT_PROP = "yieldExponent";
const char *ElastoPlasticRodMaterial::ISO_HARD_PROP = "isotropicCoefficient";
const char *ElastoPlasticRodMaterial::KIN_HARD_PROP = "kinematicTensor";
const char *ElastoPlasticRodMaterial::SUBSTEP_PROP = "substepYield";
const char *ElastoPlasticRodMaterial::MAX_SUBSTEP_PROP = "maxSubsteps";
const char *ElastoPlasticRodMaterial::TANGENT_TYPE_PROP = "tangentType";

ElastoPlasticRodMaterial::ElastoPlasticRodMaterial(const String &name,
                                                   const Properties &conf,
                                                   const Properties &props,
                                                   const Properties &globdat) : Super(name, conf, props, globdat)
{
  maxIter_ = 20;
  precision_ = 1e-5;
  substepYield_ = 0.02;
  maxSubsteps_ = 250;
  yieldType_ = EXPRESSION;
  linFraction_ = 0.;
  fixedIter_ = -1;
  materialH_.resize(0);
  argCount_ = 0;

  configure(props, globdat);
  getConfig(conf, globdat);
}

ElastoPlasticRodMaterial::~ElastoPlasticRodMaterial()
{
}

void ElastoPlasticRodMaterial::configure(const Properties &props, const Properties &globdat)
{
  using jem::util::StringUtils;
  using jive::util::DofSpace;

  Properties myProps = props.findProps(myName_);
  myProps.setConverter(newInstance<jive::util::ObjConverter>(globdat));

  Ref<DofSpace> dofs = DofSpace::get(globdat, getContext());

  idx_t ipCount;
  idx_t elemCount;
  StringVector dofNames = dofs->getTypeNames();
  String args = StringUtils::join(dofNames, ", ");

  myProps.find(ipCount, "ipCount");
  myProps.find(elemCount, "elemCount");
  dofCount_ = dofs->typeCount();
  argCount_ = dofCount_;

  double isoCoeff;
  Vector kinHard;
  Matrix kinFacts(dofCount_, dofCount_);
  isoHard_ = myProps.find(isoCoeff, ISO_HARD_PROP);
  kinHard_ = false;
  if (isoHard_)
  {
    args = args + ", h_0";
    argCount_ += 1;
  }
  if (myProps.find(kinHard, KIN_HARD_PROP))
  {
    kinHard_ = true;
    jive_helpers::vec2mat(kinFacts.transpose(), kinHard);
    for (String dofName : dofNames)
    {
      args = args + ", h_" + dofName;
      argCount_ += 1;
    }
  }

  // hardening parameters: h_0 (if isoHard_), then h_i (if kinHard_)
  const idx_t kinOffset = isoHard_ ? 1 : 0;
  materialH_.resize(argCount_ - dofCount_, argCount_ - dofCount_);
  materialH_ = 0.;
  if (isoHard_)
    materialH_(0, 0) = isoCoeff;
  if (kinHard_)
    materialH_(jem::SliceFrom(kinOffset), jem::SliceFrom(kinOffset)) = kinFacts;

  if (verbosity_ > 0)
    jem::System::debug(myName_)
        << " ...Hardening matrix of the material '" << myName_ << "':\n"
        << materialH_ << "\n";

  oldHardParams_.resize(argCount_ - dofCount_, ipCount, elemCount);
  oldHardParams_ = 0.;
  currHardParams_.resize(argCount_ - dofCount_, ipCount, elemCount);
  currHardParams_ = 0.;

  plastStrain_.resize(dofCount_);
  hardParams_.resize(argCount_ - dofCount_);
  elasticStrain_.resize(dofCount_);
  yieldArgs_.resize(argCount_);
  hardStress_.ref(yieldArgs_[jem::SliceFromTo(dofCount_, argCount_)]);
  yieldGrad_.resize(argCount_);
  stressGrad_.ref(yieldGrad_[jem::SliceTo(dofCount_)]);
  hardGrad_.ref(yieldGrad_[jem::SliceFromTo(dofCount_, argCount_)]);
  stiffGrad_.resize(dofCount_);
  hardStiffGrad_.resize(argCount_ - dofCount_);
  yieldPow_.resize(dofCount_);
  subStrain_.resize(dofCount_);
  subStrainOld_.resize(dofCount_);
  subStress_.resize(dofCount_);
  subPlast_.resize(dofCount_);
  tangStrain_.resize(dofCount_);
  tangStress_.resize(dofCount_);
  pertStrain_.resize(dofCount_);
  pertStress_.resize(dofCount_);
  dPlast_.resize(dofCount_, dofCount_);
  dHard_.resize(argCount_ - dofCount_, dofCount_);
  denomGrad_.resize(argCount_);
  dElastic_.resize(dofCount_);
  dArgs_.resize(argCount_);
  dGrad_.resize(argCount_);

  oldPlastStrains_.resize(dofCount_, ipCount, elemCount);
  oldPlastStrains_ = 0.;
  currPlastStrains_.resize(dofCount_, ipCount, elemCount);
  currPlastStrains_ = 0.;

  oldStresses_.resize(dofCount_, ipCount, elemCount);
  oldStresses_ = 0.;

  currDeltaFlow_.resize(ipCount, elemCount);
  currDeltaFlow_ = 0.;
  currDissipation_.resize(ipCount, elemCount);
  currDissipation_ = 0.;

  energyDiss_.resize(ipCount, elemCount);
  energyDiss_ = 0.;

  String yieldTypeName;
  if (myProps.find(yieldTypeName, YIELD_TYPE_PROP))
  {
    if (yieldTypeName == "Expression")
    {
      yieldType_ = EXPRESSION;
    }
    else if (yieldTypeName == "SuperEllipse")
    {
      yieldType_ = SUPER_ELLIPSE;
    }
    else
    {
      myProps.propertyError(YIELD_TYPE_PROP,
                            "invalid yield type: " + yieldTypeName + "; valid types are `Expression' and `SuperEllipse'");
    }
  }
  yieldDeriv_.resize(0);

  switch (yieldType_)
  {
  case EXPRESSION:
    if (!myProps.contains(YIELD_PROP))
      throw jem::util::PropertyException("Expected a yield function for an elasto-plastic material!");
    FuncUtils::configFunc(yieldCond_, args, YIELD_PROP, myProps, globdat);
    if (myProps.contains(YIELD_DERIV_PROP))
    {
      FuncUtils::configFuncs(yieldDeriv_, args, YIELD_DERIV_PROP, myProps, globdat);
      JEM_PRECHECK(yieldDeriv_.size() == argCount_);
    }
    break;

  case SUPER_ELLIPSE:
    if (myProps.contains(YIELD_PROP) || myProps.contains(YIELD_DERIV_PROP))
      throw jem::util::PropertyException(
          "The '" + String(YIELD_PROP) + "' and '" + YIELD_DERIV_PROP + "' properties cannot be combined with "
          + YIELD_TYPE_PROP + " = \"SuperEllipse\"!");
    if (argCount_ == dofCount_)
      throw jem::util::PropertyException(
          "The super-ellipse yield condition requires isotropic and/or kinematic hardening!");
    if (!myProps.find(yieldStrength_, YIELD_STRENGTH_PROP) || !myProps.find(yieldExponent_, YIELD_EXPONENT_PROP))
      throw jem::util::PropertyException(
          "The super-ellipse yield condition requires '" + String(YIELD_STRENGTH_PROP) + "' and '" + YIELD_EXPONENT_PROP + "'!");
    if (yieldStrength_.size() != dofCount_ || yieldExponent_.size() != dofCount_)
      throw jem::util::PropertyException(
          "'" + String(YIELD_STRENGTH_PROP) + "' and '" + YIELD_EXPONENT_PROP + "' need one entry per degree of freedom!");
    break;
  }

  myProps.find(maxIter_, jive::implict::PropNames::MAX_ITER);
  myProps.find(precision_, jive::implict::PropNames::PRECISION);
  myProps.find(substepYield_, SUBSTEP_PROP, 0., 1e30);
  myProps.find(maxSubsteps_, MAX_SUBSTEP_PROP, 1, 1000000);

  // the recursion needs the second derivatives of the yield condition. Without hardening a yielding rod has no stiffness left
  // in the flow direction: with its exact tangent the global stiffness matrix can be singular
  if (argCount_ == dofCount_)
    tangentType_ = ELASTIC;
  else
    tangentType_ = yieldType_ == SUPER_ELLIPSE ? RECURSIVE : NUMERICAL;
  String tangentTypeName;
  if (myProps.find(tangentTypeName, TANGENT_TYPE_PROP))
  {
    if (tangentTypeName == "Elastic")
      tangentType_ = ELASTIC;
    else if (tangentTypeName == "Recursive" && yieldType_ == SUPER_ELLIPSE)
      tangentType_ = RECURSIVE;
    else if (tangentTypeName == "Numerical")
      tangentType_ = NUMERICAL;
    else
      myProps.propertyError(TANGENT_TYPE_PROP,
                            "invalid tangent type: " + tangentTypeName
                                + "; valid types are `Elastic', `Numerical' and, only for the yield type `SuperEllipse', `Recursive'");
  }

  // relative to the yield value without stress, so that the unit of the yield condition does not matter (1 if it is zero)
  yieldArgs_ = 0.;
  double yieldRef = jem::numeric::abs(getYield_(yieldArgs_));
  if (!(yieldRef > 0.))
    yieldRef = 1.;
  substepSize_ = substepYield_ * yieldRef;
  yieldTol_ = precision_ * yieldRef;
}

void ElastoPlasticRodMaterial::getConfig(const Properties &conf, const Properties &globdat) const
{
  (void)globdat; // unused

  Properties myConf = conf.makeProps(myName_);

  switch (yieldType_)
  {
  case EXPRESSION:
    myConf.set(YIELD_TYPE_PROP, "Expression");
    FuncUtils::getConfig(myConf, yieldCond_, YIELD_PROP);
    if (yieldDeriv_.size() > 0)
    {
      FuncUtils::getConfig(myConf, yieldDeriv_, YIELD_DERIV_PROP);
    }
    break;

  case SUPER_ELLIPSE:
    myConf.set(YIELD_TYPE_PROP, "SuperEllipse");
    myConf.set(YIELD_STRENGTH_PROP, yieldStrength_);
    myConf.set(YIELD_EXPONENT_PROP, yieldExponent_);
    break;
  }

  if (isoHard_)
    myConf.set(ISO_HARD_PROP, materialH_(0, 0));
  if (kinHard_)
  {
    // in the order of the input, see configure
    const idx_t kinOffset = isoHard_ ? 1 : 0;
    const Matrix kinFacts = materialH_(jem::SliceFrom(kinOffset), jem::SliceFrom(kinOffset));
    Vector kinHard(dofCount_ * dofCount_);
    jive_helpers::mat2vec(kinHard, kinFacts.transpose());
    myConf.set(KIN_HARD_PROP, kinHard);
  }

  myConf.set(jive::implict::PropNames::MAX_ITER, maxIter_);
  myConf.set(jive::implict::PropNames::PRECISION, precision_);
  myConf.set(SUBSTEP_PROP, substepYield_);
  myConf.set(MAX_SUBSTEP_PROP, maxSubsteps_);
  switch (tangentType_)
  {
  case ELASTIC:
    myConf.set(TANGENT_TYPE_PROP, "Elastic");
    break;

  case RECURSIVE:
    myConf.set(TANGENT_TYPE_PROP, "Recursive");
    break;

  case NUMERICAL:
    myConf.set(TANGENT_TYPE_PROP, "Numerical");
    break;
  }
}

double ElastoPlasticRodMaterial::getYield_(const Vector &args) const
{
  switch (yieldType_)
  {
  case SUPER_ELLIPSE:
    return getSuperEllipse_(args);

  case EXPRESSION:
    break;
  }
  return yieldCond_->getValue(args.addr());
}

void ElastoPlasticRodMaterial::getYieldGrad_(const Vector &grad, const Vector &args) const
{
  switch (yieldType_)
  {
  case SUPER_ELLIPSE:
    getSuperEllipseGrad_(grad, args);
    return;

  case EXPRESSION:
    break;
  }

  if (yieldDeriv_.size() > 0)
  {
    grad = jive_helpers::evalFuncs(yieldDeriv_, args);
  }
  else
  {
    grad = jive_helpers::funcGrad(yieldCond_, args);
    for (idx_t i = 0; i < dofCount_; i++)
      if (jem::numeric::abs(args[i]) < jem::Float::EPSILON)
        grad[i] = 0.;
  }
}

// args = [s (dofCount_), h_0 (if isoHard_), h_i (dofCount_, if kinHard_)]
// f = sum_i |s_i / d_i|^p_i - (1 + h_0),  d_i = c_i - h_i

double ElastoPlasticRodMaterial::getSuperEllipse_(const Vector &args) const
{
  const idx_t kinOffset = dofCount_ + (isoHard_ ? 1 : 0);

  double f = -1.;

  for (idx_t i = 0; i < dofCount_; i++)
  {
    const double d = yieldStrength_[i] - (kinHard_ ? args[kinOffset + i] : 0.);
    yieldPow_[i] = pow(jem::numeric::abs(args[i] / d), yieldExponent_[i]);
    f += yieldPow_[i];
  }

  if (isoHard_)
    f -= args[dofCount_];

  return f;
}

// df/ds_i = p_i |s_i/d_i|^p_i sign(s_i) / |s_i|,  df/dh_i = p_i |s_i/d_i|^p_i / d_i,  df/dh_0 = -1

void ElastoPlasticRodMaterial::getSuperEllipseGrad_(const Vector &grad, const Vector &args) const
{
  const idx_t kinOffset = dofCount_ + (isoHard_ ? 1 : 0);

  for (idx_t i = 0; i < dofCount_; i++)
  {
    const double s = args[i];
    const double ppow = yieldExponent_[i] * yieldPow_[i];

    grad[i] = (jem::numeric::abs(s) < jem::Float::EPSILON) ? 0. : jem::numeric::sign(ppow / jem::numeric::abs(s), s);
    if (kinHard_)
      grad[kinOffset + i] = ppow / (yieldStrength_[i] - args[kinOffset + i]);
  }

  if (isoHard_)
    grad[dofCount_] = -1.;
}

// derivatives of the gradient above by s_i and h_i, times the changes ds_i and dh_i

void ElastoPlasticRodMaterial::getSuperEllipseGradChange_(const Vector &dGrad, const Vector &args, const Vector &dArgs) const
{
  const idx_t kinOffset = dofCount_ + (isoHard_ ? 1 : 0);

  for (idx_t i = 0; i < dofCount_; i++)
  {
    const double p = yieldExponent_[i];
    const double ppow = p * yieldPow_[i];
    const double d = yieldStrength_[i] - (kinHard_ ? args[kinOffset + i] : 0.);
    const double dh = kinHard_ ? dArgs[kinOffset + i] : 0.;
    // relative change of s_i; as in the gradient nothing for s_i = 0
    const bool zero = jem::numeric::abs(args[i]) < jem::Float::EPSILON;
    const double ds = zero ? 0. : dArgs[i] / args[i];

    dGrad[i] = zero ? 0. : ppow / args[i] * ((p - 1.) * ds + p * dh / d);
    if (kinHard_)
      dGrad[kinOffset + i] = ppow / d * (p * ds + (p + 1.) * dh / d);
  }

  if (isoHard_)
    dGrad[dofCount_] = 0.;
}

void ElastoPlasticRodMaterial::getHardVals(const Vector &hardVals, const Vector &hardParams) const
{
  // output form of the same product: no temporary
  matmul(hardVals, materialH_, hardParams);
  hardVals *= -1.;
}

void ElastoPlasticRodMaterial::getStress(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const bool inelastic)
{
  if (verbosity_ > 1)
    jem::System::debug(myName_) << "elastoplastic material behavior for element " << ielem << " and integration point " << ip << "\n";
  // start from the old state of this integration point (copied into the work arrays)
  plastStrain_ = oldPlastStrains_(ALL, ip, ielem);
  hardParams_ = oldHardParams_(ALL, ip, ielem);
  double deltaFlow = 0.;
  double dissipation = 0.;

  const bool elastic = !inelastic || isEdgeElem_(ielem);

  idx_t subCount = 0; // elastic
  double trial = 0.;
  if (elastic)
  {
    elasticStrain_ = strain - plastStrain_;
    calcElasticStress_(stress, elasticStrain_, ielem, ip);
  }
  else
  {
    trial = evalYield_(stress, strain, ielem, ip);
    subCount = countSubsteps_(trial);
  }

  if (subCount == 1)
  {
    returnMap_(stress, strain, ielem, ip, deltaFlow, trial);

    if (jem::numeric::abs(deltaFlow) > jem::Float::EPSILON)
      dissipation = dotProduct((oldStresses_(ALL, ip, ielem) + stress) / 2., plastStrain_ - oldPlastStrains_(ALL, ip, ielem));
  }
  else if (subCount > 1)
  {
    // apply the strain in equal parts, each a full update starting from the one before
    subStrainOld_ = oldStrains_(ALL, ip, ielem);
    subStress_ = oldStresses_(ALL, ip, ielem);

    for (idx_t k = 1; k <= subCount; k++)
    {
      subPlast_ = plastStrain_;
      if (k == subCount)
        subStrain_ = strain;
      else
        subStrain_ = subStrainOld_ + (strain - subStrainOld_) * (double(k) / double(subCount));

      double subFlow = 0.;
      returnMap_(stress, subStrain_, ielem, ip, subFlow, evalYield_(stress, subStrain_, ielem, ip));
      deltaFlow += subFlow;

      if (jem::numeric::abs(subFlow) > jem::Float::EPSILON)
        dissipation += dotProduct((subStress_ + stress) / 2., plastStrain_ - subPlast_);
      subStress_ = stress;
    }
  }

  currStrains_(ALL, ip, ielem) = strain;
  currPlastStrains_(ALL, ip, ielem) = plastStrain_;
  currHardParams_(ALL, ip, ielem) = hardParams_;
  currDeltaFlow_(ip, ielem) = deltaFlow;
  currDissipation_(ip, ielem) = dissipation;
}

double ElastoPlasticRodMaterial::evalYield_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip)
{
  elasticStrain_ = strain - plastStrain_;
  calcElasticStress_(stress, elasticStrain_, ielem, ip);

  for (idx_t i = 0; i < dofCount_; i++)
    yieldArgs_[i] = stress[i];
  getHardVals(hardStress_, hardParams_);

  return getYield_(yieldArgs_);
}

// Cutting plane iterations of Simo, Hughes (1998) Box 3.6 (Ortiz, Simo 1986) from plastStrain_ and hardParams_ to `strain`

idx_t ElastoPlasticRodMaterial::returnMap_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, double &deltaFlow, double yieldValue)
{
  idx_t liter = 0;

  while (true)
  {
    if (verbosity_ > 2)
      jem::System::debug(myName_) << "        iter = " << liter << ", f = " << yieldValue << "\n";
    if (liter == fixedIter_)
      break;
    // not a precheck: AdaptiveStepModule catches this and repeats the load step with a smaller one
    if (liter >= maxIter_)
      throw jem::ArithmeticException(getContext(), "the plastic update did not converge in " + String(maxIter_) + " iterations");
    if (yieldValue < yieldTol_ && fixedIter_ < 0)
    {
      if (verbosity_ > 1)
        jem::System::debug(myName_) << "        converged after " << liter << " iterations\n";
      break;
    }

    // step 3: increment of the plastic multiplier
    getYieldGrad_(yieldGrad_, yieldArgs_);

    // materialK_ as it is: edge elements are elastic (see getStress) and never get here
    if (diagStiff_)
      mulDiagStiff_(stiffGrad_, stressGrad_);
    else
      matmul(stiffGrad_, materialK_, stressGrad_);
    matmul(hardStiffGrad_, materialH_, hardGrad_);

    const double denom = dotProduct(stressGrad_, stiffGrad_) + dotProduct(hardGrad_, hardStiffGrad_);
    const double deltaDeltaFlow = yieldValue / denom;
    if (linFraction_ > 0.)
      linearizeIteration_(deltaDeltaFlow, denom);

    // step 4: plastic strain and hardening parameters
    plastStrain_ += deltaDeltaFlow * stressGrad_;
    hardParams_ += deltaDeltaFlow * hardGrad_;
    deltaFlow += deltaDeltaFlow;

    liter++;
    // step 2: stress and yield value of the new state
    yieldValue = evalYield_(stress, strain, ielem, ip);
  }

  return liter;
}

// from the yield value of the elastic trial: n = ceil(trial / substepSize_)

idx_t ElastoPlasticRodMaterial::countSubsteps_(const double trial) const
{
  if (substepSize_ <= 0.)
    return 1;

  if (trial < substepSize_)
    return trial < yieldTol_ ? 0 : 1; // 0: elastic, the trial is the result

  const double count = ceil(trial / substepSize_);

  if (count > maxSubsteps_)
  {
    static bool warned = false; // warn only once
    if (!warned)
    {
      WARN(myName_ << ": the strain increment needs " << count << " sub-increments, limited to " << maxSubsteps_ << " (maxSubsteps); the plastic update is less accurate there (reported once)");
      warned = true;
    }
    return maxSubsteps_;
  }
  return static_cast<idx_t>(count);
}

void ElastoPlasticRodMaterial::getTangent(const Matrix &tangent, const idx_t &ielem, const idx_t &ip)
{
  if (tangentType_ == ELASTIC || !(currDeltaFlow_(ip, ielem) > 0.))
  {
    getMaterialStiff(tangent, ielem, ip);
    return;
  }

  // the number of sub-increments of the last stress update, see getStress
  tangStrain_ = currStrains_(ALL, ip, ielem);
  plastStrain_ = oldPlastStrains_(ALL, ip, ielem);
  hardParams_ = oldHardParams_(ALL, ip, ielem);
  const idx_t subCount = countSubsteps_(evalYield_(tangStress_, tangStrain_, ielem, ip));

  if (tangentType_ == RECURSIVE)
    getRecursiveTangent_(tangent, ielem, ip, subCount);
  else
    getNumericalTangent_(tangent, ielem, ip, subCount);
}

void ElastoPlasticRodMaterial::repeatUpdate_(const Vector &stress, const Vector &strain, const idx_t &ielem, const idx_t &ip, const idx_t subCount, const bool linearize, const bool sameIters)
{
  plastStrain_ = oldPlastStrains_(ALL, ip, ielem);
  hardParams_ = oldHardParams_(ALL, ip, ielem);
  subStrainOld_ = oldStrains_(ALL, ip, ielem);

  // the state at the start does not depend on the strain
  dPlast_ = 0.;
  dHard_ = 0.;

  if (!sameIters)
    subIters_.clear();

  double deltaFlow = 0.; // not used
  for (idx_t k = 1; k <= subCount; k++)
  {
    if (k == subCount)
      subStrain_ = strain;
    else
      subStrain_ = subStrainOld_ + (strain - subStrainOld_) * (double(k) / double(subCount));

    linFraction_ = linearize ? double(k) / double(subCount) : 0.;
    fixedIter_ = sameIters ? subIters_[k - 1] : idx_t(-1);
    const idx_t iters = returnMap_(stress, subStrain_, ielem, ip, deltaFlow, evalYield_(stress, subStrain_, ielem, ip));
    if (!sameIters)
      subIters_.pushBack(iters);
  }
  linFraction_ = 0.;
  fixedIter_ = -1;
}

void ElastoPlasticRodMaterial::getRecursiveTangent_(const Matrix &tangent, const idx_t &ielem, const idx_t &ip, const idx_t subCount)
{
  repeatUpdate_(tangStress_, tangStrain_, ielem, ip, subCount, true, false);

  for (idx_t j = 0; j < dofCount_; j++)
  {
    dElastic_ = -1. * dPlast_[j];
    dElastic_[j] += 1.;
    matmul(tangent[j], materialK_, dElastic_);
  }
}

// chain rule for the lines of an iteration, for one strain component after the other:
//   elastic strain = strain - plastStrain_,  stress = K elastic strain,  hardening stress = -H hardParams_
//   deltaFlow = f / D,  D = stressGrad_ K stressGrad_ + hardGrad_ H hardGrad_
//   plastStrain_ += deltaFlow stressGrad_,  hardParams_ += deltaFlow hardGrad_

void ElastoPlasticRodMaterial::linearizeIteration_(const double deltaFlow, const double denom)
{
  const jem::SliceTo STRESS(dofCount_);
  const jem::SliceFrom HARD(dofCount_);

  // dD = denomGrad_ dGrad_
  matmul(denomGrad_[STRESS], materialK_.transpose(), stressGrad_);
  denomGrad_[STRESS] += stiffGrad_;
  matmul(denomGrad_[HARD], materialH_.transpose(), hardGrad_);
  denomGrad_[HARD] += hardStiffGrad_;

  for (idx_t j = 0; j < dofCount_; j++)
  {
    dElastic_ = -1. * dPlast_[j];
    dElastic_[j] += linFraction_;
    matmul(dArgs_[STRESS], materialK_, dElastic_);
    getHardVals(dArgs_[HARD], dHard_[j]);
    getSuperEllipseGradChange_(dGrad_, yieldArgs_, dArgs_);

    // df = yieldGrad_ dArgs_
    const double dDeltaFlow = (dotProduct(yieldGrad_, dArgs_) - deltaFlow * dotProduct(denomGrad_, dGrad_)) / denom;

    dPlast_[j] += dDeltaFlow * stressGrad_ + deltaFlow * dGrad_[STRESS];
    dHard_[j] += dDeltaFlow * hardGrad_ + deltaFlow * dGrad_[HARD];
  }
}

void ElastoPlasticRodMaterial::getNumericalTangent_(const Matrix &tangent, const idx_t &ielem, const idx_t &ip, const idx_t subCount)
{
  // stress and elastic energy (times 2) of the last stress update. The differences need its numbers of iterations: one more
  // or less changes the stress by about the precision, much more than the small step does
  repeatUpdate_(tangStress_, tangStrain_, ielem, ip, subCount, false, false);
  const double energy = dotProduct(tangStress_, elasticStrain_);

  for (idx_t j = 0; j < dofCount_; j++)
  {
    // half of the digits of the strain; if it is small, of the strain that alone would store the same elastic energy
    const double step = sqrt(jem::Float::EPSILON) * jem::max(jem::numeric::abs(tangStrain_[j]), sqrt(energy / materialK_(j, j)));

    pertStrain_ = tangStrain_;
    pertStrain_[j] += step;
    repeatUpdate_(pertStress_, pertStrain_, ielem, ip, subCount, false, true);
    tangent[j] = (pertStress_ - tangStress_) / step;
  }
}

void ElastoPlasticRodMaterial::applyDeform()
{
  Vector currElastStrain(currStrains_.size(0));
  Vector currStress(currStrains_.size(0));

  for (idx_t ielem = 0; ielem < currStrains_.size(2); ielem++)
  {
    for (idx_t ip = 0; ip < currStrains_.size(1); ip++)
    {
      currElastStrain = currStrains_(ALL, ip, ielem) - currPlastStrains_(ALL, ip, ielem);
      calcElasticStress_(currStress, currElastStrain, ielem, ip);

      energyPot_(ip, ielem) = 0.5 * dotProduct(currElastStrain, currStress);

      WARN_ASSERT2(currDeltaFlow_(ip, ielem) >= 0., "Negative plastic multiplier");
      energyDiss_(ip, ielem) += currDissipation_(ip, ielem);
      oldStresses_(ALL, ip, ielem) = currStress;
    }
  }

  oldHardParams_ = currHardParams_;
  oldPlastStrains_ = currPlastStrains_;
  oldStrains_ = currStrains_;

  currDeltaFlow_ = 0.;
  currDissipation_ = 0.;
}

void ElastoPlasticRodMaterial::rejectDeform()
{
  currHardParams_ = oldHardParams_;
  currPlastStrains_ = oldPlastStrains_;
  currStrains_ = oldStrains_;

  currDeltaFlow_ = 0.;
  currDissipation_ = 0.;
}

void ElastoPlasticRodMaterial::getTable(XTable &strain_table, const Vector &weights, const String &name, const IdxVector &items) const
{
  using jive::IdxVector;
  using jive::util::XTable;

  if (name == "plast_strain")
  {
    const idx_t elemCount = items.size();
    const idx_t ipCount = currPlastStrains_.size(1);
    const IdxVector columns(strain_table.columnCount());
    columns = jem::iarray(strain_table.columnCount());

    for (idx_t ie = 0; ie < elemCount; ie++)
    {
      for (idx_t ip = 0; ip < ipCount; ip++)
      {
        strain_table.addRowValues(items[ie], columns, currPlastStrains_(ALL, ip, ie));
        weights[items[ie]] += 1.;
      }
    }

    return;
  }

  if (name == "hard_params")
  {
    const idx_t elemCount = items.size();
    const idx_t ipCount = currHardParams_.size(1);
    const IdxVector columns(strain_table.columnCount());
    columns = jem::iarray(strain_table.columnCount());

    for (idx_t ie = 0; ie < elemCount; ie++)
    {
      for (idx_t ip = 0; ip < ipCount; ip++)
      {
        strain_table.addRowValues(items[ie], columns, currHardParams_(ALL, ip, ie));
        weights[items[ie]] += 1.;
      }
    }

    return;
  }

  WARN(name + " not supported by this material");
}

double ElastoPlasticRodMaterial::getDissipatedEnergy(const idx_t &ielem, const idx_t &ip) const
{
  return energyDiss_(ip, ielem);
}

double ElastoPlasticRodMaterial::getPotentialEnergy(const idx_t &ielem, const idx_t &ip) const
{
  return energyPot_(ip, ielem);
}

Ref<Material> ElastoPlasticRodMaterial::makeNew

    (const String &name, const Properties &conf, const Properties &props,
     const Properties &globdat)

{
  return newInstance<ElastoPlasticRodMaterial>(name, conf, props, globdat);
}

void ElastoPlasticRodMaterial::declare()
{
  MaterialFactory::declare(TYPE_NAME, &makeNew);
  MaterialFactory::declare(CLASS_NAME, &makeNew);
}
