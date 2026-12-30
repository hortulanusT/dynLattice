
/**
 * @file ExplicitModule.cpp
 * @author Til Gärtner
 * @brief Implementation of ExplicitModule class
 */

#include "modules/ExplicitModule.h"
#include "utils/SolverNames.h"
#include "utils/testing.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/Float.h>
#include <jem/base/IllegalInputException.h>
#include <jem/numeric/algebra/LUSolver.h>
#include <jem/util/StringUtils.h>
#include <jive/algebra/SparseMatrixObject.h>
#include <jive/geom/boxes.h>

#include <cmath>
#include <limits>

typedef jem::Tuple<double, 3> Vec3;
typedef jem::Tuple<double, 3, 3> Mat3;

//=======================================================================
//   class ExplicitModule
//=======================================================================

JEM_DEFINE_CLASS(ExplicitModule);

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------

const char *ExplicitModule::TYPE_NAME = "Explicit";
const char *ExplicitModule::SO3_DOFS = "dofs_SO3";
const char *ExplicitModule::LEN_SCALE = "lengthScale";
const char *ExplicitModule::ROT_SCALE = "rotationScale";
const char *ExplicitModule::MASS_MATRIX = "explicitMass";
const char *ExplicitModule::MASS_TYPE = "mass";
const char *ExplicitModule::CFL_FACTOR = "cflFactor";
const double ExplicitModule::CFL_DEFAULT = 0.9;
const double ExplicitModule::CONTACT_FACTOR = 0.4;
const double ExplicitModule::CONTACT_GROWTH = 1.05;
const double ExplicitModule::DIVERGED = 1e6;

//-----------------------------------------------------------------------
//   constructor & destructor
//-----------------------------------------------------------------------

ExplicitModule::ExplicitModule

    (const String &name)
    : Super(name)

{
  dtime_ = 1.0;
  cflFactor_ = 0.;
  omegaMax_ = 0.;
  critDtime_ = 0.;
  contactDtime_ = std::numeric_limits<double>::infinity();
  loggedDtime_ = 0.;
  massValid_ = false;
  updMassStep_ = false;
  massAtState_ = false;
  fintCacheValid_ = false;
  fintCacheFresh_ = false;
  rotDofsValid_ = false;
  masslessCount_ = 0;
  minStepCount_ = 0;
  contactWarned_ = false;
  modelSize_ = 0.;
  lenScale_ = 1e-3;
  rotScale_ = lenScale_;
  dofsSO3_.resize(0);
  rdofs_.resize(0, 0);
  prec_ = jive::solver::Solver::PRECISION;
  saftey_ = 0.9;
  decrFact_ = 0.8;
  incrFact_ = 1.2;
  order_ = 0;
  errorPower_ = 1;
}

ExplicitModule::~ExplicitModule()
{
}

//-----------------------------------------------------------------------
//   init
//-----------------------------------------------------------------------

Module::Status ExplicitModule::init

    (const Properties &conf, const Properties &props,
     const Properties &globdat)

{
  using jem::util::connect;
  using jem::util::StringUtils;
  using jive::implict::PropNames;

  Properties myConf = conf.makeProps(myName_);
  Properties myProps = props.findProps(myName_);
  StringVector SO3_dof_names;
  Properties params;
  Properties sparams;
  Ref<AbstractMatrix> inertia;
  Ref<DiagMatrixObject> diagInertia;

  // get the length scale
  myProps.find(lenScale_, LEN_SCALE);
  myConf.set(LEN_SCALE, lenScale_);
  rotScale_ = lenScale_;
  myProps.find(rotScale_, ROT_SCALE);
  myConf.set(ROT_SCALE, rotScale_);

  // mass type of the rods, read by the rod model from globdat
  String massType = "lumped";
  const bool givenMass = myProps.find(massType, MASS_TYPE);
  if (massType != "consistent" && massType != "lumped")
    throw jem::IllegalInputException(getContext(), String(MASS_TYPE) + " = \"" + massType +
                                                       "\": use \"consistent\" or \"lumped\"");
  myConf.set(MASS_TYPE, massType);
  globdat.set(SolverNames::LUMPED_MASS, massType == "lumped");

  // returning an address of an object pointing to the Model

  model_ = Model::get(globdat, getContext());

  // returning an address of an object pointing to class DofSpace

  dofs_ = DofSpace::get(globdat, getContext());
  cons_ = Constraints::find(dofs_, globdat);

  // invalidate_ the state of this module when the DofSpace changes.

  connect(dofs_->newSizeEvent, this, &Self::invalidate_);
  connect(dofs_->newOrderEvent, this, &Self::invalidate_);

  // SO(3) dofs: dofs_SO3 if given (must equal the model's), else the rotation dofs the model reports

  StringVector modelRotDofs;
  const bool modelHasRot = model_->takeAction(SolverNames::GET_ROT_DOFS, params, globdat) &&
                           params.find(modelRotDofs, SolverNames::ROT_DOFS);
  params.clear();
  const bool givenRot = myProps.find(SO3_dof_names, SO3_DOFS);

  if (modelHasRot && !givenRot)
  {
    SO3_dof_names.ref(modelRotDofs);
    jem::System::info(myName_) << " ...rotation dofs from the model (" << SO3_DOFS << " not given): "
                               << StringUtils::join(SO3_dof_names, ", ") << "\n";
  }
  else if (modelHasRot && !jem::equal(SO3_dof_names, modelRotDofs))
    throw jem::IllegalInputException(getContext(), String(SO3_DOFS) + " = [" + StringUtils::join(SO3_dof_names, ", ") +
                                                       "] differs from the rotation dofs of the model [" +
                                                       StringUtils::join(modelRotDofs, ", ") + "]");

  if (givenRot || modelHasRot)
  {
    JEM_PRECHECK(SO3_dof_names.size() == 3);
    // rdofs_ and the mask follow in updateMass_ at the end of init
    dofsSO3_.resize(SO3_dof_names.size());
    for (idx_t i = 0; i < SO3_dof_names.size(); i++)
      dofsSO3_[i] = dofs_->getTypeIndex(SO3_dof_names[i]);
    myConf.set(SO3_DOFS, SO3_dof_names);

    String modelType;
    props.get(modelType, "model.type");
    if (modelType == "Matrix")
    {
      props.set("model.matrix2.type", FlexMatrixBuilder::getType()->getName());
      props.set("model.matrix2.constant", false);
    }
    else
      ERR("Couldn't find matrix model, matrix2 will not be updated!")
  }

  // Initialize update condition

  if (myProps.contains(PropNames::UPDATE_COND))
    FuncUtils::configCond(updCond_, PropNames::UPDATE_COND, myProps,
                          globdat);
  else
    updCond_ = FuncUtils::newCond(true);
  FuncUtils::getConfig(myConf, updCond_, PropNames::UPDATE_COND);

  // time stepping settings
  configure(props, globdat);
  getConfig(conf, globdat);

  Globdat::getVariables(globdat).set(PropNames::DELTA_TIME, dtime_);

  // Initialize solver
  jive::solver::declareSolvers();

  params.set(ActionParams::CONSTRAINTS, cons_);
  model_->takeAction(Actions::NEW_MATRIX2, params, globdat);
  params.get(inertia, ActionParams::MATRIX2);
  params.clear();

  diagInertia = jem::dynamicCast<DiagMatrixObject>(inertia);

  if (diagInertia)
    mode_ = DIAGONAL;
  else if (massType == "lumped")
    mode_ = LUMPED;
  else
    mode_ = CONSISTENT;

  // prepare solver for modes
  if (mode_ == DIAGONAL)
  {
    massInv_.resize(dofs_->dofCount());
    Globdat::storeFor("LumpedMass", diagInertia, this, globdat);

    myConf.set("mode", "diagonal");

    if (givenMass && massType == "lumped")
      jem::System::info(myName_) << " ...diagonal mass matrix (no rotation dofs): " << MASS_TYPE << " = \"lumped\" has no further effect\n";
  }
  else
  {
    // CONSISTENT, and LUMPED (needed when constraints link dofs; its matrix also feeds the gyroscopic force)
    sparams = newSolverParams(globdat, inertia, nullptr, dofs_);
    model_->takeAction(Actions::GET_SOLVER_PARAMS, sparams, globdat);
    solver_ = newSolver("explicitSolver", myConf, myProps, sparams, globdat);
    solver_->setMode(Solver::LENIENT_MODE);
    solver_->setPrecision(prec_ / 2);
    solver_->configure(myProps);
    solver_->getConfig(myConf);

    myConf.set("mode", mode_ == LUMPED ? "lumped" : "consistent");

    if (mode_ == LUMPED)
      jem::System::info(myName_) << " ...lumped mass: node blocks inverted directly (sparse solver if constraints link dofs)\n";
  }

  // Initialize the global simulation time and the time step number as
  // well as the constraints
  params.clear();
  Globdat::initTime(globdat);
  Globdat::initStep(globdat);
  model_->takeAction(Actions::INIT, params, globdat);

  // cancel() goes back to this state if the first step is rejected. updateOld only saves vectors that exist: in a run from
  // rest get creates them here, with zeros
  Vector disp;
  Vector velo;
  StateVector::get(disp, jive::model::STATE0, dofs_, globdat);
  StateVector::get(velo, jive::model::STATE1, dofs_, globdat);
  StateVector::updateOld(dofs_, globdat);

  updateMass_(globdat);
  logMaxFrequency_(globdat);

  // size of the model: diagonal of the box around all nodes
  NodeSet nodes = NodeSet::get(globdat, getContext());
  Matrix coords(nodes.rank(), nodes.size());
  Vector box(2 * nodes.rank());
  nodes.getCoords(coords);
  jive::geom::getBoundingBox(box, coords);
  modelSize_ = jive::geom::sizeofBox(box);

  return OK;
}

//-----------------------------------------------------------------------
//   shutdown
//-----------------------------------------------------------------------

void ExplicitModule::shutdown(const Properties &globdat)
{
  (void)globdat; // unused

  if (minStepCount_ > 0)
    jem::System::warn() << myName_ << " : " << minStepCount_
                        << " steps at the smallest time step were accepted with an error above the precision\n";

  model_ = nullptr;
  solver_ = nullptr;
  dofs_ = nullptr;
  updCond_ = nullptr;
}

//-----------------------------------------------------------------------
//   configure
//-----------------------------------------------------------------------

void ExplicitModule::configure

    (const Properties &props, const Properties &globdat)

{
  (void)globdat; // unused

  using jive::implict::PropNames;
  Properties myProps = props.findProps(myName_);

  myProps.find(prec_, PropNames::PRECISION);
  myProps.find(dtime_, PropNames::DELTA_TIME, 0., NAN);

  // LeapFrog with cflFactor takes its step from the limit: minDTime and maxDTime are not tied to deltaTime
  const double dtimeBound = cflFactor_ > 0. ? static_cast<double>(NAN) : dtime_;

  minDtime_ = dtime_ / 100.;
  myProps.find(minDtime_, PropNames::MIN_DTIME, 0., dtimeBound);

  maxDtime_ = dtime_ * 100.;
  myProps.find(maxDtime_, PropNames::MAX_DTIME, dtimeBound, NAN);

  myProps.find(saftey_, "stepSaftey", 0.5, 1.);
  myProps.find(incrFact_, "increaseFactor", 1., 2.);
  myProps.find(decrFact_, "decreaseFactor", 0., 1.);
}

//-----------------------------------------------------------------------
//   getConfig
//-----------------------------------------------------------------------

void ExplicitModule::getConfig

    (const Properties &conf, const Properties &globdat) const

{
  (void)globdat; // unused

  using jive::implict::PropNames;
  Properties myConf = conf.makeProps(myName_);

  myConf.set(PropNames::PRECISION, prec_);
  myConf.set(PropNames::DELTA_TIME, dtime_);
  myConf.set(PropNames::MIN_DTIME, minDtime_);
  myConf.set(PropNames::MAX_DTIME, maxDtime_);
  myConf.set("stepSaftey", saftey_);
  myConf.set("increaseFactor", incrFact_);
  myConf.set("decreaseFactor", decrFact_);
}

//-----------------------------------------------------------------------
//   advance
//-----------------------------------------------------------------------
void ExplicitModule::advance(const Properties &globdat)
{
  Properties params;

  // outputs of the finished step have been written by now; the cached copy
  // stays valid for getForce(), which compares the state before using it
  globdat.erase(ActionParams::INT_VECTOR);
  globdat.erase(MASS_MATRIX);

  // check if mass needs to be updated (not if the last step already built it at its end state)
  updMassStep_ = FuncUtils::evalCond(*updCond_, globdat);
  massValid_ = massValid_ && (!updMassStep_ || massAtState_);
  if (!massValid_)
    updateMass_(globdat);
  massAtState_ = false;

  // update time in models and boundary conditions
  Globdat::advanceTime(dtime_, globdat);
  Globdat::advanceStep(globdat);
  model_->takeAction(Actions::ADVANCE, params, globdat);
}

//-----------------------------------------------------------------------
//   cancel
//-----------------------------------------------------------------------
void ExplicitModule::cancel(const Properties &globdat)
{
  Properties params;

  // update time in models and boundary conditions
  dropCommittedForce_(globdat);
  massAtState_ = false;
  Globdat::restoreTime(globdat);
  Globdat::restoreStep(globdat);
  StateVector::restoreNew(dofs_, globdat);
  model_->takeAction(Actions::CANCEL, params, globdat);
}

//-----------------------------------------------------------------------
//   commit
//-----------------------------------------------------------------------
bool ExplicitModule::commit(const Properties &globdat)
{
  double error;
  Properties params;
  bool accept;

  SolverInfo::get(globdat).get(error, SolverInfo::RESIDUAL);

  accept = true;
  if (model_->takeAction(Actions::CHECK_COMMIT, params, globdat))
  {
    params.find(accept, ActionParams::ACCEPT);
  }
  accept = accept && (error <= prec_ || dtime_ <= minDtime_);

  // the error says how much shorter the next try has to be: not possible with NaN
  if (!accept && std::isnan(error))
    throw jem::ArithmeticException(getContext(), "the error of a time step of " + String(dtime_) +
                                                     " is not a number: use a smaller deltaTime or maxDTime");

  // at minDTime a step is accepted whatever its error: say so (not for a fixed step, minDTime = maxDTime)
  if (accept && error > prec_ && minDtime_ < maxDtime_)
  {
    if (minStepCount_ == 0)
      jem::System::warn() << myName_ << " : a step at the smallest time step " << dtime_
                          << " is accepted with an error of " << error << " > precision " << prec_
                          << " (counted until the end of the run)\n";
    minStepCount_++;
  }

  const double dtime_next = getErrorStep_(error, accept);

  if (accept)
  {
    checkDiverged_(globdat);
    params.clear();
    evalCommittedForce_(globdat);
    // contact limit: at once down with the contacts of this force evaluation, slowly up again, since a step that
    // changes back and forth with chattering contacts does not conserve energy
    contactDtime_ = jem::min(getContactStep_(globdat), CONTACT_GROWTH * contactDtime_);
    model_->takeAction(Actions::COMMIT, params, globdat);
    Globdat::commitStep(globdat);
    Globdat::commitTime(globdat);
    StateVector::updateOld(dofs_, globdat);
    publishCommittedForce_(globdat);
  }
  else
    dropCommittedForce_(globdat);
  dtime_ = jem::min(dtime_next, contactDtime_);

  // log a new step size only (to the six digits of the log); limitStep_ also changes dtime_, so compare with the last
  // one in the log
  if (jem::numeric::abs(dtime_ - loggedDtime_) > 1e-6 * dtime_)
  {
    jem::System::info(myName_) << " ...Adapting time step size to " << dtime_ << "\n";
    if (dtime_ >= maxDtime_ && dtime_ > minDtime_)
      jem::System::info(myName_) << " !!! Largest allowed time step !!!\n";
    // getMinContactStep_: minDTime of the input (LeapFrog sets minDtime_ to its step)
    if (dtime_ <= getMinContactStep_() && dtime_ < maxDtime_)
      jem::System::info(myName_) << " !!! Smallest allowed time step !!!\n";
    loggedDtime_ = dtime_;
  }
  Globdat::getVariables(globdat).set(jive::implict::PropNames::DELTA_TIME,
                                     dtime_);

  return accept;
}

//-----------------------------------------------------------------------
//   checkDiverged_
//-----------------------------------------------------------------------

void ExplicitModule::checkDiverged_(const Properties &globdat) const
{
  using jem::Float;

  Vector disp;
  StateVector::get(disp, dofs_, globdat);

  // a rotation, or a model without extent (a single point), only has to be finite
  const double maxDisp = modelSize_ > 0. ? DIVERGED * modelSize_ : Float::MAX_VALUE;

  for (idx_t idof = 0; idof < disp.size(); idof++)
  {
    const bool isRot = idof < isRotDof_.size() && isRotDof_[idof];

    // also true for NaN
    if (!(jem::numeric::abs(disp[idof]) <= (isRot ? Float::MAX_VALUE : maxDisp)))
    {
      double time;
      globdat.get(time, Globdat::TIME);
      throw jem::ArithmeticException(getContext(), String("the run has diverged: ") + (isRot ? "rotation " : "displacement ") +
                                                       String(disp[idof]) + " at t = " + String(time) +
                                                       ", the size of the model is " + String(modelSize_));
    }
  }
}

//-----------------------------------------------------------------------
//   getAcce
//-----------------------------------------------------------------------
void ExplicitModule::getAcce(const Vector &a,
                             const Ref<Constraints> &cons,
                             const Vector &fres,
                             const Properties &globdat)
{
  (void)globdat; // unused

  // Compute acceleration; linked dofs make the reduced lumped matrix non-diagonal: sparse solver
  if (mode_ == CONSISTENT || (mode_ == LUMPED && cons.get() && cons->masterDofCount() > 0))
  {
    static bool reported = false;
    if (mode_ == LUMPED && !reported)
    {
      reported = true;
      jem::System::info(myName_) << " ...lumped mass: constraints link dofs, using the sparse solver\n";
    }
    solver_->solve(a, fres);
  }
  else
  {
    // a = f / m, fixed dofs get their value (DIAGONAL: all dofs; LUMPED: all but the rotations)
    a = massInv_ * fres;
    if (cons.get())
      jive::util::setSlaveDofs(a, *cons);

    if (mode_ == LUMPED)
    {
      for (idx_t k = 0; k < masslessCount_; k++)
        if (!cons.get() || !cons->isSlaveDof(massless_[k]))
          throw jem::ArithmeticException("Zero mass at a free dof cannot be inversed!");

      for (idx_t inode = 0; inode < rdofs_.size(1); inode++)
        if (rdofs_(0, inode) >= 0)
          solveRotBlock_(a, cons, fres, inode);
    }
  }
}

//-----------------------------------------------------------------------
//   solveRotBlock_
//-----------------------------------------------------------------------
void ExplicitModule::solveRotBlock_(const Vector &a, const Ref<Constraints> &cons, const Vector &fres, const idx_t inode) const
{
  // M_FF a_F = f_F - M_FS a_S, F free and S fixed dofs (a holds a_S, zero at the free dofs);
  // the fixed dofs get identity rows, which keeps B symmetric positive definite
  Vec3 rhs;
  Mat3 B;
  jem::Tuple<bool, 3> fixed;
  for (idx_t i = 0; i < 3; i++)
    fixed[i] = cons.get() && cons->isSlaveDof(rdofs_(i, inode));
  for (idx_t i = 0; i < 3; i++)
  {
    rhs[i] = fixed[i] ? 0. : fres[rdofs_(i, inode)];
    for (idx_t j = 0; j < 3; j++)
    {
      B(i, j) = (fixed[i] || fixed[j]) ? (i == j ? 1. : 0.) : rotMass_(i, j, inode);
      if (!fixed[i])
        rhs[i] -= rotMass_(i, j, inode) * a[rdofs_(j, inode)];
    }
  }

  double det;
  if (!jem::numeric::invert(B, det) || det < 0.) // closed-form 3x3 inverse of JEM
    throw jem::ArithmeticException("Zero (or negative) rotational mass block cannot be inversed!");

  const Vec3 acce = matmul(B, rhs);
  for (idx_t i = 0; i < 3; i++)
    if (!fixed[i])
      a[rdofs_(i, inode)] = acce[i];
}

//-----------------------------------------------------------------------
//   updateVec
//-----------------------------------------------------------------------
void ExplicitModule::updateVec(const Vector &y_new,
                               const Vector &y_old,
                               const Vector &delta_y,
                               const bool rot)
{
  y_new = y_old + delta_y;

  if (rot)
  {
    const idx_t rotCount = dofsSO3_.size();
    Vector r_node(rotCount);
    Vector d_r(rotCount);
    Matrix R_old(rotCount, rotCount);
    Matrix R_new(rotCount, rotCount);
    Matrix V_upd(rotCount, rotCount);
    Vector y_add(rotCount);

    for (idx_t inode = 0; inode < rdofs_.size(1); inode++)
    {
      r_node = y_old[rdofs_[inode]];
      d_r = delta_y[rdofs_[inode]];

      expVec(R_old, r_node);
      expVec(V_upd, d_r);
      mul3(R_new, V_upd, R_old);

      logMat(r_node, R_new);

      // logMat gives |r| <= pi: of r + 2 pi k r/|r| take the one closest to the additive prediction y_add
      y_add = y_new[rdofs_[inode]];
      const double r_norm = norm2(r_node);
      if (r_norm > jive_helpers::TINY)
      {
        const double turns = (dotProduct(y_add, r_node) / r_norm - r_norm) / (2. * M_PI);
        const idx_t k = static_cast<idx_t>(floor(turns + 0.5));
        if (k != 0)
          r_node *= (r_norm + 2. * M_PI * static_cast<double>(k)) / r_norm;
      }
      else
      {
        // no rotation: a multiple of 2 pi about the axis of the prediction
        const double y_norm = norm2(y_add);
        const idx_t k = static_cast<idx_t>(floor(y_norm / (2. * M_PI) + 0.5));
        if (k != 0)
          r_node += (2. * M_PI * static_cast<double>(k) / y_norm) * y_add;
      }

      y_new[rdofs_[inode]] = r_node;
    }
  }
}

//-----------------------------------------------------------------------
//   getForce
//-----------------------------------------------------------------------
Vector
ExplicitModule::getForce(const Vector &fint,
                         const Vector &fext,
                         const Properties &globdat,
                         const bool mayReuse)
{
  Properties params;

  // Get the internal and external force vectors for this configuration
  fext = 0.0;
  fint = 0.0;

  params.set(ActionParams::EXT_VECTOR, fext);
  params.set(ActionParams::INT_VECTOR, fint);
  params.set(ActionParams::CONSTRAINTS, cons_);
  if (mode_ != DIAGONAL)
    params.set(ActionParams::MATRIX2, solver_->getMatrix());

  model_->takeAction(Actions::GET_CONSTRAINTS, params, globdat);
  model_->takeAction(Actions::GET_EXT_VECTOR, params, globdat);

  // The state is the committed one if nothing touched it since the commit;
  // then the internal force of the output pass can be reused.
  bool reuse = false;
  if (fintCacheValid_ && mayReuse)
  {
    Vector disp;
    StateVector::get(disp, dofs_, globdat);
    reuse = jem::testall(disp == fintCacheDisp_);
  }

  if (reuse)
  {
    fint = fintCache_;
    // only the gyroscopic term depends on the (new) mass matrix
    if (mode_ != DIAGONAL)
      model_->takeAction(SolverNames::GET_GYRO_VECTOR, params, globdat);

#ifndef NDEBUG
    Vector fintFresh(fint.size());
    Properties checkParams;
    fintFresh = 0.0;
    checkParams.set(ActionParams::INT_VECTOR, fintFresh);
    if (mode_ != DIAGONAL)
      checkParams.set(ActionParams::MATRIX2, solver_->getMatrix());
    model_->takeAction(Actions::GET_INT_VECTOR, checkParams, globdat);
    const double scale = 1. + norm2(fintFresh);
    JEM_ASSERT2(norm2(Vector(fintFresh - fint)) <= 1e-9 * scale,
                "reused internal force differs from a fresh evaluation");
#endif
  }
  else
  {
    model_->takeAction(Actions::GET_INT_VECTOR, params, globdat);
  }

  return Vector(fext - fint);
}

//-----------------------------------------------------------------------
//   getStartForce_
//-----------------------------------------------------------------------

Vector ExplicitModule::getStartForce_(const Vector &fint,
                                      const Vector &fext,
                                      const Properties &globdat)
{
  double t_new;
  double t_old;

  globdat.get(t_new, Globdat::TIME);
  globdat.get(t_old, Globdat::OLD_TIME);
  JEM_ASSERT2(jem::numeric::abs(t_new - dtime_ - t_old) <= 1e-12 * (jem::numeric::abs(t_new) + dtime_),
              "the old time is not the start of the step");

  globdat.set(Globdat::TIME, t_old);
  Vector fres = getForce(fint, fext, globdat, true);
  globdat.set(Globdat::TIME, t_new);

  return fres;
}

//-----------------------------------------------------------------------
//   getEndForce_
//-----------------------------------------------------------------------

Vector ExplicitModule::getEndForce_(const Vector &fint,
                                    const Vector &fext,
                                    const Vector &gyroVelo,
                                    const Properties &globdat)
{
  Properties params;

  fext = 0.0;
  fint = 0.0;

  params.set(ActionParams::EXT_VECTOR, fext);
  params.set(ActionParams::INT_VECTOR, fint);
  params.set(ActionParams::CONSTRAINTS, cons_);

  model_->takeAction(Actions::GET_CONSTRAINTS, params, globdat);
  model_->takeAction(Actions::GET_EXT_VECTOR, params, globdat);

  // the evaluation of evalCommittedForce_ (without MATRIX2), kept for the commit
  model_->takeAction(Actions::GET_INT_VECTOR, params, globdat);
  fintCache_.resize(fint.size());
  fintCache_ = fint;
  fintCacheValid_ = false;
  fintCacheFresh_ = true;

  StateVector::store(gyroVelo, jive::model::STATE1, dofs_, globdat);
  if (mode_ != DIAGONAL)
  {
    params.set(ActionParams::MATRIX2, solver_->getMatrix());
    model_->takeAction(SolverNames::GET_GYRO_VECTOR, params, globdat);
  }

  return Vector(fext - fint);
}

//-----------------------------------------------------------------------
//   evalCommittedForce_
//-----------------------------------------------------------------------

void ExplicitModule::evalCommittedForce_(const Properties &globdat)
{
  Properties params;
  const idx_t dofCount = dofs_->dofCount();

  // already evaluated at this state by getEndForce_
  if (fintCacheFresh_)
  {
    fintCacheFresh_ = false;
    return;
  }

  fintCache_.resize(dofCount);
  fintCache_ = 0.0;

  // the same evaluation the next step starts with (no output load case,
  // no MATRIX2, i.e. without the gyroscopic term)
  params.set(ActionParams::INT_VECTOR, fintCache_);
  model_->takeAction(Actions::GET_INT_VECTOR, params, globdat);
}

//-----------------------------------------------------------------------
//   publishCommittedForce_
//-----------------------------------------------------------------------

void ExplicitModule::publishCommittedForce_(const Properties &globdat)
{
  Vector disp;
  StateVector::get(disp, dofs_, globdat);
  fintCacheDisp_.ref(Vector(disp.clone()));
  fintCacheValid_ = true;

  // Publish the cached force to the global data container
  globdat.set(ActionParams::INT_VECTOR, fintCache_.clone());

  // only a reference; output modules evaluate the gyroscopic force with it (none for DIAGONAL)
  if (mode_ != DIAGONAL)
    globdat.set(MASS_MATRIX, solver_->getMatrix());
}

//-----------------------------------------------------------------------
//   dropCommittedForce_
//-----------------------------------------------------------------------

void ExplicitModule::dropCommittedForce_(const Properties &globdat)
{
  if (fintCacheValid_)
    globdat.erase(ActionParams::INT_VECTOR);
  globdat.erase(MASS_MATRIX);
  fintCacheValid_ = false;
  fintCacheFresh_ = false;
}

//-----------------------------------------------------------------------
//   updateMass_
//-----------------------------------------------------------------------

void ExplicitModule::updateMass_(const Properties &globdat)
{
  Properties params;

  jem::System::info(myName_)
      << " ...Updating mass information for explicit solver\n";
  model_->takeAction(Actions::UPD_MATRIX2, params, globdat);

  // the SO(3) dof indices change only with the dof space
  if (dofsSO3_.size() && !rotDofsValid_)
  {
    IdxVector iitems(dofs_->getItems()->size());
    iitems = jem::iarray(dofs_->getItems()->size());

    jem::System::info(myName_)
        << " ...Updating SO(3) dof indices for explicit solver\n";

    rdofs_.resize(dofsSO3_.size(), dofs_->getItems()->size());
    for (idx_t idof = 0; idof < dofsSO3_.size(); idof++)
      dofs_->getDofsForType(rdofs_(idof, ALL), iitems, dofsSO3_[idof]);
    updRotMask_();
    rotDofsValid_ = true;
  }

  if (mode_ == DIAGONAL)
  {
    Ref<DiagMatrixObject> inertia;
    Globdat::findFor(inertia, "LumpedMass", this, globdat);

    massInv_ = inertia->getValues();
    if (jem::testany(massInv_ <= jem::Limits<double>::TINY_VALUE))
      throw jem::ArithmeticException(
          "Zero (or negative) masses cannot be inversed!");
    massInv_ = 1 / massInv_;
  }

  if (mode_ == LUMPED)
    updBlocks_();

  if (mode_ == CONSISTENT)
  {
    // the lumped mass of two-node elements is 3/2 of the diagonal of the consistent one
    jive::algebra::SparseMatrixObject *sparse = dynamic_cast<jive::algebra::SparseMatrixObject *>(solver_->getMatrix());
    massInv_.resize(sparse ? dofs_->dofCount() : idx_t(0));
    if (sparse)
      sparse->getDiagonal(massInv_);
    for (idx_t idof = 0; idof < massInv_.size(); idof++)
      massInv_[idof] = massInv_[idof] > 0. ? 2. / massInv_[idof] / 3. : 0.;
  }

  globdat.set(SolverNames::INVERSE_MASS, massInv_);

  massValid_ = true;
}

//-----------------------------------------------------------------------
//   updBlocks_
//-----------------------------------------------------------------------

void ExplicitModule::updBlocks_()
{
  jive::algebra::SparseMatrixObject *sparse =
      dynamic_cast<jive::algebra::SparseMatrixObject *>(solver_->getMatrix());

  if (!sparse)
    throw jem::IllegalInputException(getContext(), "mass = \"lumped\" needs a sparse mass matrix");

  const IdxVector rowOffsets(sparse->getRowOffsets());
  const IdxVector colIndices(sparse->getColumnIndices());
  const Vector values(sparse->getValues());
  const idx_t dofCount = dofs_->dofCount();
  const idx_t nodeCount = rdofs_.size(1);

  const char *notBlockDiagonal = "mass = \"lumped\": the mass matrix is not block diagonal";

  massInv_.resize(dofCount);
  massInv_ = 0.;
  massless_.resize(dofCount);
  masslessCount_ = 0;
  rotMass_.resize(3, 3, nodeCount);
  rotMass_ = 0.;

  // entries outside the rotation blocks: diagonal
  for (idx_t irow = 0; irow < dofCount; irow++)
  {
    // isRotDof_ is empty for models without rotation dofs
    if (irow < isRotDof_.size() && isRotDof_[irow])
      continue;

    double diag = 0.;
    for (idx_t k = rowOffsets[irow]; k < rowOffsets[irow + 1]; k++)
    {
      if (colIndices[k] == irow)
        diag += values[k];
      else if (jem::numeric::abs(values[k]) > 0.)
        throw jem::IllegalInputException(getContext(), notBlockDiagonal);
    }
    if (diag < 0.)
      throw jem::ArithmeticException("Negative masses cannot be inversed!");
    if (diag <= jem::Limits<double>::TINY_VALUE)
      massless_[masslessCount_++] = irow; // fine as long as it is constrained, checked in getAcce
    else
      massInv_[irow] = 1. / diag;
  }

  // rotation blocks of the nodes
  for (idx_t inode = 0; inode < nodeCount; inode++)
  {
    if (rdofs_(0, inode) < 0)
      continue;

    for (idx_t i = 0; i < 3; i++)
    {
      const idx_t irow = rdofs_(i, inode);
      for (idx_t k = rowOffsets[irow]; k < rowOffsets[irow + 1]; k++)
      {
        idx_t j = 0;
        while (j < 3 && rdofs_(j, inode) != colIndices[k])
          j++;
        if (j < 3)
          rotMass_(i, j, inode) += values[k];
        else if (jem::numeric::abs(values[k]) > 0.)
          throw jem::IllegalInputException(getContext(), notBlockDiagonal);
      }
    }
  }
}

//-----------------------------------------------------------------------
//   logMaxFrequency_
//-----------------------------------------------------------------------

void ExplicitModule::logMaxFrequency_(const Properties &globdat)
{
  Properties params;
  double omega = 0.;

  if (!model_->takeAction(SolverNames::GET_MAX_FREQUENCY, params, globdat))
    return; // no rods

  params.get(omega, SolverNames::MAX_FREQUENCY);

  if (omega <= 0.)
    return;

  if (std::isinf(omega))
  {
    jem::System::warn() << myName_ << " : an element of the rods has no mass: no bound for the time step from the rods\n";
    return;
  }

  omegaMax_ = omega;

  jem::System::info(myName_) << " ...highest element frequency of the rods " << omega
                             << " rad/s, critical LeapFrog step 2/omega = " << 2. / omega << " s\n";
}

//-----------------------------------------------------------------------
//   initStepCap_
//-----------------------------------------------------------------------

void ExplicitModule::initStepCap_(const Properties &conf, const Properties &props, const Properties &globdat,
                                  const double limit)
{
  using jive::implict::PropNames;

  Properties myProps = props.findProps(myName_);
  Properties myConf = conf.makeProps(myName_);

  critDtime_ = omegaMax_ > 0. ? limit / omegaMax_ : 0.;
  cflFactor_ = CFL_DEFAULT;
  const bool givenFactor = myProps.find(cflFactor_, CFL_FACTOR, 0., NAN);

  if (cflFactor_ > 0. && critDtime_ <= 0.)
  {
    // no rods, no limit; but a cflFactor set by the user is an error
    if (givenFactor)
      throw jem::IllegalInputException(getContext(), String(CFL_FACTOR) + ": the model has no rod frequency");
    cflFactor_ = 0.;
  }
  myConf.set(CFL_FACTOR, cflFactor_);

  if (cflFactor_ <= 0.)
    return;
  if (minDtime_ >= maxDtime_)
  {
    if (givenFactor)
      jem::System::info(myName_) << " ...fixed time step (minDTime = maxDTime): " << CFL_FACTOR << " has no effect\n";
    return;
  }

  const bool givenMin = myProps.contains(PropNames::MIN_DTIME);
  const char *setBy = maxDtime_ < cflFactor_ * critDtime_ ? PropNames::MAX_DTIME : CFL_FACTOR;

  maxDtime_ = jem::min(maxDtime_, cflFactor_ * critDtime_);
  if (givenMin && minDtime_ > maxDtime_)
  {
    maxDtime_ = minDtime_;
    setBy = PropNames::MIN_DTIME;
  }
  dtime_ = jem::min(dtime_, maxDtime_);
  // leave the error control room to go below the limit
  if (!givenMin)
    minDtime_ = dtime_ / 100.;

  myConf.set(PropNames::DELTA_TIME, dtime_);
  myConf.set(PropNames::MIN_DTIME, minDtime_);
  myConf.set(PropNames::MAX_DTIME, maxDtime_);
  Globdat::getVariables(globdat).set(PropNames::DELTA_TIME, dtime_);

  jem::System::info(myName_) << " ...largest time step " << maxDtime_ << " s = " << maxDtime_ / critDtime_
                             << " x critical step, set by " << setBy << "\n";
}

//-----------------------------------------------------------------------
//   warnAboveCrit_
//-----------------------------------------------------------------------

void ExplicitModule::warnAboveCrit_(const String &scheme) const
{
  if (critDtime_ > 0. && dtime_ > critDtime_ && (cflFactor_ > 0. || minDtime_ >= maxDtime_))
    jem::System::warn() << myName_ << " : time step " << dtime_ << " is above the critical " << scheme << " step "
                        << critDtime_ << " (from the frequency of the rods): unstable\n";
}

//-----------------------------------------------------------------------
//   getErrorStep_
//-----------------------------------------------------------------------

double ExplicitModule::getErrorStep_(const double error, const bool accept) const
{
  // Hairer, Norsett, Wanner (1993), Eq. (4.12)
  double dtime_next = saftey_ * (dtime_ * pow(prec_ / error, 1. / static_cast<double>(errorPower_)));

  // after an accepted step at most incrFact_ times larger, never below decrFact_ times the old one, within
  // [minDtime_, maxDtime_] (a step rejected by the model can have a small error)
  if (accept)
    dtime_next = jem::min(dtime_next, incrFact_ * dtime_);
  return jem::min(jem::max(dtime_next, decrFact_ * dtime_, minDtime_), maxDtime_);
}

//-----------------------------------------------------------------------
//   getContactStep_
//-----------------------------------------------------------------------

double ExplicitModule::getContactStep_(const Properties &globdat)
{
  const double noLimit = std::numeric_limits<double>::infinity();

  // only a step that follows from cflFactor; a fixed one stays
  if (cflFactor_ <= 0. || critDtime_ <= 0.)
    return noLimit;

  Properties params;
  contactStiff_.resize(dofs_->dofCount());
  contactStiff_ = 0.;
  params.set(SolverNames::CONTACT_STIFFNESS, contactStiff_);
  if (!model_->takeAction(SolverNames::GET_CONTACT_STIFFNESS, params, globdat))
    return noLimit; // no contact model

  if (massInv_.size() == 0)
    throw jem::IllegalInputException(getContext(), "contact time step: the consistent mass needs a sparse matrix");

  // omega^2 of the contacts: largest stiffness / mass; the consistent mass is at least a third of the lumped one
  const double bound = mode_ == CONSISTENT ? 3. : 1.;
  double omega2 = 0.;
  for (idx_t idof = 0; idof < contactStiff_.size(); idof++)
    if (contactStiff_[idof] > 0.)
      omega2 = jem::max(omega2, contactStiff_[idof] * (bound * massInv_[idof]));

  if (omega2 <= 0.)
    return noLimit;

  // first limit: stable, as the highest frequency of rods and contact together is at most
  // sqrt(omega_rods^2 + omega_contact^2); second limit: about four steps per hit of a stiff contact, to keep the energy
  const double limit = jem::min(cflFactor_ * critDtime_ / sqrt(1. + omega2 / (omegaMax_ * omegaMax_)),
                                CONTACT_FACTOR * 2. / sqrt(omega2));
  const double minStep = getMinContactStep_();

  if (limit < minStep && !contactWarned_)
  {
    jem::System::warn() << myName_ << " : contact asks for a time step of " << limit << ", but minDTime keeps it at "
                        << minStep << ": the run can become unstable (reported once)\n";
    contactWarned_ = true;
  }

  return jem::max(limit, minStep);
}

//-----------------------------------------------------------------------
//   limitStep_
//-----------------------------------------------------------------------

bool ExplicitModule::limitStep_(const Properties &globdat, const double factor)
{
  const double contactStep = getContactStep_(globdat);
  if (dtime_ <= factor * contactStep)
    return false;

  dtime_ = contactStep;
  contactDtime_ = contactStep;
  Globdat::advanceTime(dtime_, globdat); // t_{n+1} = t_n + the shorter step
  Globdat::getVariables(globdat).set(jive::implict::PropNames::DELTA_TIME, dtime_);
  return true;
}

//-----------------------------------------------------------------------
//   getMinContactStep_
//-----------------------------------------------------------------------

double ExplicitModule::getMinContactStep_() const
{
  return minDtime_;
}

//-----------------------------------------------------------------------
//   updRotMask_
//-----------------------------------------------------------------------

void ExplicitModule::updRotMask_()
{
  isRotDof_.resize(dofs_->dofCount());
  isRotDof_ = false;

  for (idx_t iRot = 0; iRot < rdofs_.size(0); iRot++)
    for (idx_t iNode = 0; iNode < rdofs_.size(1); iNode++)
    {
      const idx_t idof = rdofs_(iRot, iNode);
      if (idof >= 0 && idof < isRotDof_.size())
        isRotDof_[idof] = true;
    }
}

//-----------------------------------------------------------------------
//   invalidate_
//-----------------------------------------------------------------------

void ExplicitModule::invalidate_()
{
  massValid_ = false;
  fintCacheValid_ = false;
  rotDofsValid_ = false;
}

//-----------------------------------------------------------------------
//   setPrecision
//-----------------------------------------------------------------------

void ExplicitModule::setPrecision(double eps)
{
  prec_ = eps;
}

//-----------------------------------------------------------------------
//   getPrecision
//-----------------------------------------------------------------------

double
ExplicitModule::getPrecision() const
{
  return prec_;
}

//-----------------------------------------------------------------------
//   getQuality
//-----------------------------------------------------------------------

double
ExplicitModule::getQuality(const Vector &y_pre, const Vector &y_cor, const bool rot)
{
  // one division for the rotations: lenScale_ / rotScale_ = 1 exactly for the default rotScale_ = lenScale_
  const double rotDiv = lenScale_ / rotScale_;
  Vector y_diff = Vector(y_pre - y_cor);

  // rotation vectors: the rotation between the two, log(R_pre R_cor^T), so that a jump of a vector by 2 pi is no
  // error. For parallel vectors (planar runs) that is the plain difference, which is kept.
  if (rot)
  {
    const idx_t rotCount = dofsSO3_.size();
    Vector r_pre(rotCount);
    Vector r_cor(rotCount);
    Vector r_diff(rotCount);
    Matrix R_pre(rotCount, rotCount);
    Matrix R_cor(rotCount, rotCount);
    Matrix R_diff(rotCount, rotCount);

    for (idx_t inode = 0; inode < rdofs_.size(1); inode++)
    {
      if (rdofs_(0, inode) < 0)
        continue;
      r_pre = y_pre[rdofs_[inode]];
      r_cor = y_cor[rdofs_[inode]];
      // exactly parallel (zero cross product)
      if (jem::numeric::abs(r_pre[1] * r_cor[2] - r_pre[2] * r_cor[1]) +
              jem::numeric::abs(r_pre[2] * r_cor[0] - r_pre[0] * r_cor[2]) +
              jem::numeric::abs(r_pre[0] * r_cor[1] - r_pre[1] * r_cor[0]) <=
          0.)
        continue;

      expVec(R_pre, r_pre);
      expVec(R_cor, r_cor);
      mul3(R_diff, R_pre, R_cor.transpose());
      logMat(r_diff, R_diff);
      y_diff[rdofs_[inode]] = r_diff;
    }
  }

  for (idx_t i = 0; i < y_diff.size(); i++)
    if (i >= isRotDof_.size() || !isRotDof_[i])
      y_diff[i] /= lenScale_;
    else
      y_diff[i] /= rotDiv;
  return norm2(y_diff) / sqrt(static_cast<double>(y_diff.size()));
}
