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
const double LeapFrogModule::REDO_FACTOR = 1.1;

//-----------------------------------------------------------------------
//   constructor & destructor
//-----------------------------------------------------------------------

LeapFrogModule::LeapFrogModule(const String &name)
    : Super(name), accValid_(false), cflMinDtime_(0.), cflMaxDtime_(std::numeric_limits<double>::infinity())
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

  warnAboveCrit_("LeapFrog");

  Vector fint(dofCount);
  Vector fext(dofCount);
  Vector fres(dofCount);
  Vector u, v, u_old, v_old;
  Vector a_old(dofCount);
  Vector dv(dofCount);
  Vector du(dofCount);
  Vector u_new(dofCount);
  Vector v_half(dofCount);
  Vector v_new(dofCount);
  Vector a_new(dofCount);

  // the state of the last step, all at t_n; copies, as the new state overwrites it
  StateVector::get(u, STATE[0], dofs_, globdat);
  StateVector::get(v, STATE[1], dofs_, globdat);
  u_old.ref(Vector(u.clone()));
  v_old.ref(Vector(v.clone()));

  // reuse a_n from the last step if still valid
  if (accValid_)
    StateVector::get(a_old, STATE[2], dofs_, globdat);
  else
  {
    fres = getStartForce_(fint, fext, globdat);
    getAcce(a_old, cons_, fres, globdat);

    // a contact that is closed already at the start must not open again within one long step
    const double contactStep = getContactStep_(globdat);
    if (dtime_ > contactStep)
    {
      dtime_ = contactStep;
      contactDtime_ = contactStep;
      Globdat::advanceTime(dtime_, globdat);
      Globdat::getVariables(globdat).set(jive::implict::PropNames::DELTA_TIME, dtime_);
    }
  }

  while (true)
  {
    // kick: v_{n+1/2} = v_n + dt/2 a_n
    dv = 0.5 * dtime_ * a_old;
    updateVec(v_half, v_old, dv);

    // drift: exp(u_{n+1}) = exp(dt v_{n+1/2}) exp(u_n) for the rotations
    du = dtime_ * v_half;
    updateVec(u_new, u_old, du, true);

    // predict v_{n+1} with a_n, for the gyroscopic force
    updateVec(v_new, v_half, dv);
    StateVector::store(u_new, STATE[0], dofs_, globdat);
    StateVector::store(v_new, STATE[1], dofs_, globdat);

    // rotational inertia at u_{n+1}
    if (updMassStep_)
    {
      updateMass_(globdat);
      massAtState_ = true;
    }

    // a_{n+1} at u_{n+1}, t_{n+1}
    fres = getEndForce_(fint, fext, globdat);
    getAcce(a_new, cons_, fres, globdat);

    // a contact closed that is much too stiff for this step: take the step again from t_n, shorter
    const double contactStep = getContactStep_(globdat);
    if (dtime_ <= REDO_FACTOR * contactStep)
      break;

    dtime_ = contactStep;
    contactDtime_ = contactStep;
    Globdat::advanceTime(dtime_, globdat); // t_{n+1} = t_n + the shorter step
    Globdat::getVariables(globdat).set(jive::implict::PropNames::DELTA_TIME, dtime_);
  }

  // kick: v_{n+1} = v_{n+1/2} + dt/2 a_{n+1}
  dv = 0.5 * dtime_ * a_new;
  updateVec(v_new, v_half, dv);

  StateVector::store(v_new, STATE[1], dofs_, globdat);
  StateVector::store(a_new, STATE[2], dofs_, globdat);
  accValid_ = true;

  // no error estimate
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
  // also called by init
  Properties myProps = props.findProps(myName_);

  // a deltaTime switches the default cflFactor off
  const bool givenDtime = myProps.contains(jive::implict::PropNames::DELTA_TIME);
  cflFactor_ = givenDtime ? 0. : CFL_DEFAULT;
  myProps.find(cflFactor_, CFL_FACTOR, 0., NAN);
  if (!givenDtime && cflFactor_ <= 0.)
    throw jem::IllegalInputException(getContext(), "no time step: set deltaTime, or a cflFactor above 0");

  Super::configure(props, globdat);
  // no error estimate: no step size control (only contact shortens the step)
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
    throw jem::IllegalInputException(getContext(), "the model has no rod frequency to compute the time step from: "
                                                   "set deltaTime and no cflFactor");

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

double LeapFrogModule::getMinContactStep_() const
{
  return cflMinDtime_;
}

//-----------------------------------------------------------------------
//   cancel, invalidateAcce_
//-----------------------------------------------------------------------

void LeapFrogModule::cancel(const Properties &globdat)
{
  // evaluate a_n again: it may not match the restored state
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
