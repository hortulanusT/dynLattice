/**
 * @file LeapFrogModule.cpp
 * @author Til Gärtner
 * @brief Implementation of leap-frog time integration algorithm
 *
 * Leap-frog in its velocity-Verlet form: all state vectors at the full step.
 */

#include "modules/LeapFrogModule.h"
#include "utils/testing.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/IllegalInputException.h>

#include <limits>

JEM_DEFINE_CLASS(LeapFrogModule);

//=======================================================================
//   class LeapFrogModule
//=======================================================================

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------

const char *LeapFrogModule::TYPE_NAME = "LeapFrog";
const char *LeapFrogModule::CFL_FACTOR = "cflFactor";

//-----------------------------------------------------------------------
//   constructor & destructor
//-----------------------------------------------------------------------

LeapFrogModule::LeapFrogModule(const String &name)
    : Super(name), accValid_(false), critDtime_(0.), cflMinDtime_(0.), cflMaxDtime_(std::numeric_limits<double>::infinity())
{
}

LeapFrogModule::~LeapFrogModule()
{
}

//-----------------------------------------------------------------------
//   solve
//-----------------------------------------------------------------------

void LeapFrogModule::solve(const Properties &info, const Properties &globdat)

{
  using jive::model::STATE;
  const idx_t dofCount = dofs_->dofCount();

  if (dtime_ > critDtime_ && critDtime_ > 0.)
    jem::System::warn() << myName_ << " : time step " << dtime_ << " is above the critical LeapFrog step " << critDtime_
                        << " (2/omega of the rods): unstable\n";

  Vector fint(dofCount);
  Vector fext(dofCount);
  Vector fres(dofCount);
  Vector u_old, v_old;
  Vector a_old(dofCount);
  Vector dv(dofCount);
  Vector du(dofCount);
  Vector u_new(dofCount);
  Vector v_half(dofCount);
  Vector v_new(dofCount);
  Vector a_new(dofCount);

  // the state of the last step, all at t_n
  StateVector::get(u_old, STATE[0], dofs_, globdat);
  StateVector::get(v_old, STATE[1], dofs_, globdat);

  // a_n from the end of the last step; on the first step and after a cancel or a dof change from u_n at t_n
  if (accValid_)
    StateVector::get(a_old, STATE[2], dofs_, globdat);
  else
  {
    fres = getStartForce_(fint, fext, globdat);
    getAcce(a_old, cons_, fres, globdat);
  }

  // kick: v_{n+1/2} = v_n + dt/2 a_n
  dv = 0.5 * dtime_ * a_old;
  updateVec(v_half, v_old, dv);

  // drift: exp(u_{n+1}) = exp(dt v_{n+1/2}) exp(u_n) for the rotations
  du = dtime_ * v_half;
  updateVec(u_new, u_old, du, true);

  // the gyroscopic force at the end needs v_{n+1}, which needs a_{n+1}: predicted with a_n (second order)
  updateVec(v_new, v_half, dv);
  StateVector::store(u_new, STATE[0], dofs_, globdat);
  StateVector::store(v_new, STATE[1], dofs_, globdat);

  // the rotational inertia at u_{n+1}; it serves the next step too
  if (updMassStep_)
  {
    updateMass_(globdat);
    massAtState_ = true;
  }

  // a_{n+1} at u_{n+1}, t_{n+1}
  fres = getEndForce_(fint, fext, globdat);
  getAcce(a_new, cons_, fres, globdat);

  // kick: v_{n+1} = v_{n+1/2} + dt/2 a_{n+1}
  dv = 0.5 * dtime_ * a_new;
  updateVec(v_new, v_half, dv);

  StateVector::store(v_new, STATE[1], dofs_, globdat);
  StateVector::store(a_new, STATE[2], dofs_, globdat);
  accValid_ = true;

  // no error estimate: the step is fixed (see configure)
  info.set(SolverInfo::RESIDUAL, 0.);
}

//-----------------------------------------------------------------------
//   init, configure
//-----------------------------------------------------------------------

Module::Status LeapFrogModule::init(const Properties &conf, const Properties &props, const Properties &globdat)
{
  Status status = Super::init(conf, props, globdat);
  critDtime_ = omegaMax_ > 0. ? 2. / omegaMax_ : 0.;
  conf.makeProps(myName_).set(CFL_FACTOR, cflFactor_);
  if (cflFactor_ > 0.)
    setCflStep_(conf, globdat);
  accValid_ = false;
  jem::util::connect(dofs_->newSizeEvent, this, &Self::invalidateAcce_);
  jem::util::connect(dofs_->newOrderEvent, this, &Self::invalidateAcce_);

  return status;
}

void LeapFrogModule::configure(const Properties &props, const Properties &globdat)
{
  // also called by init. Without an error estimate the adaptive control would grow the step every step:
  // keep deltaTime (with cflFactor: the step of init)
  Properties myProps = props.findProps(myName_);

  cflFactor_ = 0.;
  myProps.find(cflFactor_, CFL_FACTOR, 0., NAN);

  Super::configure(props, globdat);
  minDtime_ = dtime_;
  maxDtime_ = dtime_;

  if (cflFactor_ > 0.)
  {
    cflMinDtime_ = 0.;
    cflMaxDtime_ = std::numeric_limits<double>::infinity();
    myProps.find(cflMinDtime_, jive::implict::PropNames::MIN_DTIME, 0., NAN);
    myProps.find(cflMaxDtime_, jive::implict::PropNames::MAX_DTIME, 0., NAN);
    if (cflMinDtime_ > cflMaxDtime_)
      throw jem::IllegalInputException(getContext(), "minDTime is larger than maxDTime");
  }
}

//-----------------------------------------------------------------------
//   setCflStep_
//-----------------------------------------------------------------------

void LeapFrogModule::setCflStep_(const Properties &conf, const Properties &globdat)
{
  using jive::implict::PropNames;

  if (critDtime_ <= 0.)
    throw jem::IllegalInputException(getContext(), String(CFL_FACTOR) + ": the model has no rod frequency, give deltaTime");

  const char *setBy = CFL_FACTOR;

  dtime_ = cflFactor_ * critDtime_;
  if (dtime_ > cflMaxDtime_)
  {
    dtime_ = cflMaxDtime_;
    setBy = PropNames::MAX_DTIME;
  }
  if (dtime_ < cflMinDtime_)
  {
    dtime_ = cflMinDtime_;
    setBy = PropNames::MIN_DTIME;
  }
  minDtime_ = dtime_;
  maxDtime_ = dtime_;

  Properties myConf = conf.makeProps(myName_);
  myConf.set(PropNames::DELTA_TIME, dtime_);
  myConf.set(PropNames::MIN_DTIME, minDtime_);
  myConf.set(PropNames::MAX_DTIME, maxDtime_);
  Globdat::getVariables(globdat).set(PropNames::DELTA_TIME, dtime_);

  jem::System::info(myName_) << " ...time step " << dtime_ << " s = " << dtime_ / critDtime_
                             << " x critical step, set by " << setBy << "\n";
}

//-----------------------------------------------------------------------
//   cancel, invalidateAcce_
//-----------------------------------------------------------------------

void LeapFrogModule::cancel(const Properties &globdat)
{
  // the restored acceleration may not belong to the restored state (first step): evaluate it again
  Super::cancel(globdat);
  accValid_ = false;
}

void LeapFrogModule::invalidateAcce_()
{
  accValid_ = false;
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------

Ref<Module> LeapFrogModule::makeNew(const String &name, const Properties &conf,
                                    const Properties &props, const Properties &globdat)

{
  (void)conf;    // unused
  (void)props;   // unused
  (void)globdat; // unused

  return newInstance<Self>(name);
}

//-----------------------------------------------------------------------
//   declare
//-----------------------------------------------------------------------

void LeapFrogModule::declare()
{
  using jive::app::ModuleFactory;

  ModuleFactory::declare(TYPE_NAME, &LeapFrogModule::makeNew);
}
