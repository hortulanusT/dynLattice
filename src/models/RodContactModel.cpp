/**
 * @file RodContactModel.cpp
 * @author Til Gärtner
 * @brief Implementation of RodContactModel class
 */

#include "models/RodContactModel.h"
#include "utils/SolverNames.h"
#include "utils/helpers.h"
#include "utils/testing.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/Float.h>
#include <limits>

using jem::SliceTo;

/// @brief Whether two of the given boxes overlap (column = box)
static inline bool boxesOverlap(const Matrix &boxMin, const Matrix &boxMax, const idx_t i, const idx_t j)
{
  bool overlap = true;
  for (idx_t idof = 0; idof < boxMin.size(0); idof++)
    overlap &= boxMax(idof, i) >= boxMin(idof, j) && boxMax(idof, j) >= boxMin(idof, i);
  return overlap;
}

JEM_DEFINE_CLASS(RodContactModel);

//=======================================================================
//   class RodContactModel
//=======================================================================

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------

const char *RodContactModel::TYPE_NAME = "RodContact";
const char *RodContactModel::PENALTY_PROP = "penalty";
const char *RodContactModel::PENALTY_NTS_PROP = "penaltyNTS";
const char *RodContactModel::PENALTY_STS_PROP = "penaltySTS";
const char *RodContactModel::RADIUS_PROP = "radius";
const char *RodContactModel::DAMPING_PROP = "damping";
const char *RodContactModel::VERBOSE_PROP = "verbose";
const double RodContactModel::SEARCH_MARGIN = 1.;

//-----------------------------------------------------------------------
//   constructor
//-----------------------------------------------------------------------
RodContactModel::RodContactModel

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat) : Model(name)
{
  using jive::implict::PropNames;

  // Get the Properties associated with this model
  Properties myProps = props.findProps(myName_);
  Properties myConf = conf.makeProps(myName_);

  // Get the nodes
  allNodes_ = NodeSet::get(globdat, getContext());

  // Get the elements
  allElems_ = ElementSet::get(globdat, getContext());

  // Get the DOFSpace
  dofs_ = DofSpace::get(globdat, getContext());

  // Get the list of rods
  StringVector rodNames;
  myProps.get(rodNames, LatticeModel::ROD_LIST_PROP);
  rodList_.resize(rodNames.size());
  rodNodes_.resize(rodNames.size());
  for (idx_t iRod = 0; iRod < rodNames.size(); iRod++)
  {
    rodList_[iRod] = ElementGroup::get(rodNames[iRod], allElems_, globdat, getContext());
    rodNodes_[iRod].ref(rodList_[iRod].getNodeIndices());
  }

  // the cached node dofs depend on the numbering of the DofSpace
  nodeDofsValid_ = false;
  jem::util::connect(dofs_->newSizeEvent, this, &RodContactModel::invalidateNodeDofs_);
  jem::util::connect(dofs_->newOrderEvent, this, &RodContactModel::invalidateNodeDofs_);

  // Initialize the internal shape.
  myProps.makeProps("shape").set("numPoints", allElems_.maxElemNodeCount());
  shape_ = newInstance<Line3D>("shape", myConf, myProps);

  // rod and nodes of every element, and the rod elements at every node (a joint node belongs to several rods)
  elemRod_.resize(allElems_.size());
  elemRod_ = -1;
  elemNodes_.resize(shape_->nodeCount(), allElems_.size());
  elemNodes_ = -1;

  IdxVector inodes(shape_->nodeCount());
  IdxVector elemCount(allNodes_.size());
  elemCount = 0;
  for (idx_t iRod = 0; iRod < rodList_.size(); iRod++)
    for (idx_t iElem : rodList_[iRod].getIndices())
    {
      allElems_.getElemNodes(inodes, iElem);
      elemRod_[iElem] = iRod;
      elemNodes_[iElem] = inodes;
      for (idx_t inode : inodes)
        elemCount[inode]++;
    }

  nodeElems_.resize(max(elemCount), allNodes_.size());
  nodeElems_ = -1;
  elemCount = 0;
  for (idx_t iRod = 0; iRod < rodList_.size(); iRod++)
    for (idx_t iElem : rodList_[iRod].getIndices())
    {
      inodes = elemNodes_[iElem];
      for (idx_t inode : inodes)
      {
        nodeElems_(elemCount[inode], inode) = iElem;
        elemCount[inode]++;
      }
    }

  // get the radius
  myProps.get(radius_, RADIUS_PROP);
  myConf.set(RADIUS_PROP, radius_);

  // get the penalty parameters: penalty holds for a contact type that is not given on its own
  double penalty = 0.;
  if (!(myProps.contains(PENALTY_STS_PROP) && myProps.contains(PENALTY_NTS_PROP)))
    penalty = jive_helpers::getPenalty(myProps, PENALTY_PROP, radius_, false, globdat);
  penaltySTS_ = penaltyNTS_ = penalty;
  myProps.find(penaltySTS_, PENALTY_STS_PROP);
  myProps.find(penaltyNTS_, PENALTY_NTS_PROP);
  if (!jem::isTiny(penaltySTS_ - penaltyNTS_))
    jem::System::warn() << myName_ << ": " << PENALTY_STS_PROP << " and " << PENALTY_NTS_PROP
                        << " differ, so the contact energy jumps when a contact changes type\n";

  myConf.set(PENALTY_STS_PROP, penaltySTS_);
  myConf.set(PENALTY_NTS_PROP, penaltyNTS_);

  // damping, as a fraction of critical; above 0.15 the time step could be too long where nodes meet (it doubles there)
  damping_ = 0.;
  myProps.find(damping_, DAMPING_PROP, 0., 0.15);
  myConf.set(DAMPING_PROP, damping_);

  // initialize the contact update conditions
  if (myProps.contains(PropNames::UPDATE_COND))
    FuncUtils::configCond(updCond_, PropNames::UPDATE_COND, myProps,
                          globdat);
  else
    updCond_ = FuncUtils::newCond(true);
  FuncUtils::getConfig(myConf, updCond_, PropNames::UPDATE_COND);

  contactsA_.clear();
  contactsB_.clear();

  // the penalty energy of the last force evaluation
  contactEnergy_ = 0.;
  nodeEnergy_.resize(allNodes_.size());
  nodeEnergy_ = 0.;
  nodeStiff_.resize(allNodes_.size());
  nodeStiff_ = 0.;

  // get the verbosity
  verbose_ = false;
  myProps.find(verbose_, VERBOSE_PROP);
  myConf.set(VERBOSE_PROP, verbose_);
}

//-----------------------------------------------------------------------
//   takeAction
//-----------------------------------------------------------------------
bool RodContactModel::takeAction

    (const String &action,
     const Properties &params,
     const Properties &globdat)
{
  if (action == Actions::INIT)
  {
    Vector disp;
    IdxVector elemsA;
    IdxVector elemsB;

    // Get the current displacements.
    StateVector::get(disp, dofs_, globdat);

    // Find the contacts
    findContacts_(elemsA, elemsB, disp);

    // build the contact blacklist
    computeBlacklist_(elemsA, elemsB, disp);

    return true;
  }

  if (action == Actions::GET_MATRIX0 || action == Actions::GET_INT_VECTOR)
  {
    Ref<MatrixBuilder> mbld;
    Vector fint;
    Vector disp;
    IdxVector elemsA;
    IdxVector elemsB;
    String loadCase = "";

    // Get the action-specific parameters.
    if (action == Actions::GET_MATRIX0)
    {
      params.get(mbld, ActionParams::MATRIX0);
    }
    else
    {
      mbld = newInstance<NullMatrixBuilder>();
    }
    params.get(fint, ActionParams::INT_VECTOR);

    // Get the current displacements.
    StateVector::get(disp, dofs_, globdat);

    // the energy of this evaluation, zero if no contact is possible (before the early return)
    contactEnergy_ = 0.;
    viscPower_ = 0.;
    nodeEnergy_ = 0.;
    nodeStiff_ = 0.;
#ifndef NDEBUG
    energyDisp_.ref(Vector(disp.clone()));
#endif

    // get the load case
    globdat.find(loadCase, jive::app::PropNames::LOAD_CASE);

    if (FuncUtils::evalCond(*updCond_, globdat) || loadCase != "output")
    {
      // find possible contacts if they need to be updated
      findContacts_(elemsA, elemsB, disp);
      contactsA_.clear();
      contactsB_.clear();
    }
    else
    {
      // use the old contacts if no need to be updated is there
      elemsA = contactsA_.toArray();
      elemsB = contactsB_.toArray();
    }

    if (elemsA.size() == 0) // skip the computation if no actual contact possible
    {
      return true;
    }

    // Compute the contact effects
    computeContacts_(contactEnergy_, viscPower_, nodeEnergy_, nodeStiff_, *mbld, fint, elemsA, elemsB, disp, globdat);

    return true;
  }

  if (action == SolverNames::GET_CONTACT_STIFFNESS)
  {
    // of the last force evaluation; the same value for all directions of a node. The damping raises the frequency of the
    // contact for the time step, and the stiffness with its square
    const double dampFact = pow(jive_helpers::getDampedFactor(damping_), 2);
    Vector stiff;
    params.get(stiff, SolverNames::CONTACT_STIFFNESS);
    if (!nodeDofsValid_)
      updNodeDofs_();

    // (nodes added after this model, e.g. by SpringMass, are not in contact)
    for (idx_t inode = 0; inode < nodeStiff_.size(); inode++)
      if (nodeStiff_[inode] > 0.)
        for (idx_t i = 0; i < shape_->globalRank(); i++)
          stiff[nodeDofs_(i, inode)] += dampFact * nodeStiff_[inode];

    return true;
  }

  if (action == Actions::GET_TABLE)
  {
    Ref<XTable> table;
    Vector weights;
    String name;
    // Get the action-specific parameters.
    params.get(table, ActionParams::TABLE);
    params.get(weights, ActionParams::TABLE_WEIGHTS);
    params.get(name, ActionParams::TABLE_NAME);

    // the penalty energy per node of the last force evaluation; the rod model adds the strain energy to potentialEnergy
    if (name == "contactEnergy" || name == "potentialEnergy")
    {
      if (table->getRowItems() != allNodes_.getData())
        return false;

      const idx_t jCol = table->addColumn(name);

      for (idx_t inode = 0; inode < nodeEnergy_.size(); inode++)
        table->addValue(inode, jCol, nodeEnergy_[inode]);

      // energies are sums over the nodes (no averaging), as in the rod model; the ParaViewModule multiplies by the weights
      weights = 1.;

      return true;
    }

    IdxVector jtypes(3);

    if (name == "F_contact")
    {
      jtypes = table->addColumns(dofs_->getTypeNames()[SpecialCosseratRodModel::TRANS_PART]);
    }
    else if (name == "M_contact")
    {
      jtypes = table->addColumns(dofs_->getTypeNames()[SpecialCosseratRodModel::ROT_PART]);
    }
    else
    {
      return false;
    }

    // Get the current displacements.
    Vector disp;
    StateVector::get(disp, dofs_, globdat);

    // Compute the contact effects
    Ref<MatrixBuilder> mbld;
    mbld = newInstance<NullMatrixBuilder>();

    Vector fint(disp.size());
    fint = 0.;

    if (contactsA_.toArray().size() != 0) // skip the computation if no actual contact possible
    {
      // the energy of this evaluation is not stored (it would count twice at COMMIT)
      double energy = 0.;
      double viscPower = 0.;
      Vector nodeEnergy(allNodes_.size());
      Vector nodeStiff(allNodes_.size());
      computeContacts_(energy, viscPower, nodeEnergy, nodeStiff, *mbld, fint, contactsA_.toArray(), contactsB_.toArray(), disp, globdat);
    }

    // Add the contact forces to the table
    IdxVector jdofs(jtypes.size());

    // iterate through the nodes
    for (idx_t inode : IdxVector(jem::iarray(allNodes_.size())))
    {
      dofs_->getDofIndices(jdofs, inode, jtypes);
      table->addRowValues(inode, jtypes, Vector(fint[jdofs]));
    }

    weights = -1.;

    return true;
  }

  if (action == Actions::COMMIT)
  {
    // the last force evaluation was made at the committed state (see ExplicitModule::commit)
#ifndef NDEBUG
    Vector disp;
    StateVector::get(disp, dofs_, globdat);

    if (energyDisp_.size() > 0)
    {
      JEM_ASSERT2(disp.size() == energyDisp_.size(), "contact energy: state of the last force evaluation differs in size");
      for (idx_t i = 0; i < disp.size(); i++)
        JEM_ASSERT2(jem::numeric::abs(disp[i] - energyDisp_[i]) <= 0., "contact energy is not the one of the committed state"); // bit-identical
    }
#endif

    Properties vars = Globdat::getVariables(globdat);
    double E_contact = 0.;
    double E_pot = 0.;
    double E_visc = 0.;
    double E_contactVisc = 0.;

    viscEnergy_ += jive_helpers::getStepEnergy(oldViscPower_, viscPower_, globdat);
    oldViscPower_ = viscPower_;
    vars.find(E_visc, "viscousEnergy");
    vars.find(E_contactVisc, "contactDissipation");
    vars.set("viscousEnergy", E_visc + viscEnergy_);
    vars.set("contactDissipation", E_contactVisc + viscEnergy_);

    vars.find(E_contact, "contactEnergy");
    vars.find(E_pot, "potentialEnergy");

    vars.set("contactEnergy", E_contact + contactEnergy_);
    vars.set("potentialEnergy", E_pot + contactEnergy_);

    return true;
  }

  return false;
}

//-----------------------------------------------------------------------
//   findContacts
//-----------------------------------------------------------------------
void RodContactModel::findContacts_

    (IdxVector &elementsA,
     IdxVector &elementsB,
     const Vector &disp) const
{
  // a diverged state (NaN or infinite, e.g. a trial step that will be rejected) has no contacts; the grid can not
  // handle its boxes
  if (!(jem::numeric::abs(sum(disp)) <= jem::Float::MAX_VALUE))
    return;

  // the box of an element takes part in many rod pairs, so compute every box
  // once per call and only compare boxes afterwards
  Matrix elemBoxMin;
  Matrix elemBoxMax;
  getElementBoxes_(elemBoxMin, elemBoxMax, disp);

  if (!searchValid_(elemBoxMin, elemBoxMax))
  {
    IdxVector beamsA;
    IdxVector beamsB;
    // store the possible contact Pairs
    ArrayBuffer<idx_t> beamAElements;
    ArrayBuffer<idx_t> beamBElements;

    searchBoxMin_.ref(Matrix(elemBoxMin - 0.5 * SEARCH_MARGIN * radius_));
    searchBoxMax_.ref(Matrix(elemBoxMax + 0.5 * SEARCH_MARGIN * radius_));

    findPossibleBeams_(beamsA, beamsB, searchBoxMin_, searchBoxMax_);

    for (idx_t i = 0; i < beamsA.size(); i++)
    {
      IdxVector contactAElements;
      IdxVector contactBElements;

      findPossibleElements_(contactAElements, contactBElements, beamsA[i], beamsB[i], searchBoxMin_, searchBoxMax_);

      beamAElements.pushBack(contactAElements.begin(), contactAElements.end());
      beamBElements.pushBack(contactBElements.begin(), contactBElements.end());
    }

    foundA_.ref(beamAElements.toArray());
    foundB_.ref(beamBElements.toArray());
  }

  // only the pairs whose current boxes overlap
  elementsA.resize(foundA_.size());
  elementsB.resize(foundB_.size());
  idx_t count = 0;
  for (idx_t i = 0; i < foundA_.size(); i++)
    if (boxesOverlap(elemBoxMin, elemBoxMax, foundA_[i], foundB_[i]))
    {
      elementsA[count] = foundA_[i];
      elementsB[count] = foundB_[i];
      count++;
    }
  elementsA.ref(IdxVector(elementsA[SliceTo(count)]));
  elementsB.ref(IdxVector(elementsB[SliceTo(count)]));
}

//-----------------------------------------------------------------------
//   searchValid_
//-----------------------------------------------------------------------
bool RodContactModel::searchValid_

    (const Matrix &elemBoxMin,
     const Matrix &elemBoxMax) const
{
  if (searchBoxMin_.size(1) == 0)
    return false; // no search yet

  for (idx_t iElem = 0; iElem < elemRod_.size(); iElem++)
    if (elemRod_[iElem] >= 0)
      for (idx_t idof = 0; idof < elemBoxMin.size(0); idof++)
        if (elemBoxMin(idof, iElem) < searchBoxMin_(idof, iElem) || elemBoxMax(idof, iElem) > searchBoxMax_(idof, iElem))
          return false;

  return true;
}

//-----------------------------------------------------------------------
//   getElementBoxes_
//-----------------------------------------------------------------------

void RodContactModel::getElementBoxes_

    (Matrix &elemBoxMin,
     Matrix &elemBoxMax,
     const Vector &disp) const
{
  const idx_t nodeCount = shape_->nodeCount();
  const idx_t globalRank = shape_->globalRank();

  if (!nodeDofsValid_)
    updNodeDofs_();

  IdxVector nodes(nodeCount);
  Matrix poss(globalRank, nodeCount);

  // columns of elements outside the rods stay unused
  elemBoxMin.resize(globalRank, allElems_.size());
  elemBoxMax.resize(globalRank, allElems_.size());

  for (idx_t iRod = 0; iRod < rodList_.size(); iRod++)
  {
    for (idx_t iElem : rodList_[iRod].getIndices())
    {
      allElems_.getElemNodes(nodes, iElem);
      allNodes_.getSomeCoords(poss, nodes);
      for (idx_t inode = 0; inode < nodeCount; inode++)
        for (idx_t idof = 0; idof < globalRank; idof++)
          poss(idof, inode) += disp[nodeDofs_(idof, nodes[inode])];

      for (idx_t idof = 0; idof < globalRank; idof++)
      {
        elemBoxMin(idof, iElem) = min(poss(idof, ALL)) - radius_;
        elemBoxMax(idof, iElem) = max(poss(idof, ALL)) + radius_;
      }
    }
  }
}

//-----------------------------------------------------------------------
//   findPossibleBeams_
//-----------------------------------------------------------------------

void RodContactModel::findPossibleBeams_

    (IdxVector &beamsA,
     IdxVector &beamsB,
     const Matrix &elemBoxMin,
     const Matrix &elemBoxMax) const
{
  const idx_t globalRank = shape_->globalRank();
  const idx_t rodCount = rodList_.size();

  // store the possible contact Pairs
  ArrayBuffer<idx_t> beamACandidates;
  ArrayBuffer<idx_t> beamBCandidates;

  // the box of a rod encloses the boxes of its elements; this gives the same
  // numbers as a box around the rod nodes, since min(a - r, b - r) = min(a, b) - r
  Matrix boxes(2 * globalRank, rodCount); // lower corner, upper corner
  Matrix boxMin = boxes(SliceTo(globalRank), ALL);
  Matrix boxMax = boxes(SliceFrom(globalRank), ALL);

  for (idx_t iRod = 0; iRod < rodCount; iRod++)
  {
    const IdxVector elems = rodList_[iRod].getIndices();

    boxMin[iRod] = elemBoxMin[elems[0]];
    boxMax[iRod] = elemBoxMax[elems[0]];
    for (idx_t iElem : elems)
    {
      for (idx_t idof = 0; idof < globalRank; idof++)
      {
        boxMin(idof, iRod) = jem::min(boxMin(idof, iRod), elemBoxMin(idof, iElem));
        boxMax(idof, iRod) = jem::max(boxMax(idof, iRod), elemBoxMax(idof, iElem));
      }
    }
  }

  Ref<GridBoxManager> grid = newInstance<GridBoxManager>(globalRank);
  grid->addBoxes(boxes, 0);

  IdxVector neighbors(rodCount);
  for (idx_t iRod = 0; iRod < rodCount; iRod++)
  {
    // the grid gives the neighbors in any order
    const idx_t count = grid->findBoxNeighbors(neighbors, iRod);
    IdxVector sorted = neighbors[SliceTo(count)];
    jem::sort(sorted);

    for (idx_t k = count - 1; k >= 0 && sorted[k] > iRod; k--)
    {
      beamACandidates.pushBack(iRod);
      beamBCandidates.pushBack(sorted[k]);
    }
  }

  beamsA.resize(beamACandidates.size());
  beamsA = beamACandidates.toArray();
  beamsB.resize(beamBCandidates.size());
  beamsB = beamBCandidates.toArray();
}

//-----------------------------------------------------------------------
//   findPossibleElements_
//-----------------------------------------------------------------------
void RodContactModel::findPossibleElements_

    (IdxVector &elemsA,
     IdxVector &elemsB,
     const idx_t &beamA,
     const idx_t &beamB,
     const Matrix &elemBoxMin,
     const Matrix &elemBoxMax) const
{
  // store the possible contact Pairs
  ArrayBuffer<idx_t> beamACandidates;
  ArrayBuffer<idx_t> beamBCandidates;

  // element indices (not IDs): the element boxes and computeContacts_ address elements by index
  const IdxVector rodElemsA = rodList_[beamA].getIndices();
  const IdxVector rodElemsB = rodList_[beamB].getIndices();
  const idx_t countB = rodElemsB.size();
  Array<bool> skipB(countB);

  // elements sharing a node with the other beam can not be in contact
  for (idx_t jB = 0; jB < countB; jB++)
    skipB[jB] = elemTouchesRod_(rodElemsB[jB], beamA);

  // iterate over the elements of beam A
  for (idx_t iElemA : rodElemsA)
  {
    if (elemTouchesRod_(iElemA, beamB))
      continue;

    for (idx_t jB = 0; jB < countB; jB++)
    {
      if (skipB[jB])
        continue;

      const idx_t jElemB = rodElemsB[jB];
      if (boxesOverlap(elemBoxMin, elemBoxMax, iElemA, jElemB))
      {
        beamACandidates.pushBack(iElemA);
        beamBCandidates.pushBack(jElemB);
      }
    }
  }

  elemsA.resize(beamACandidates.size());
  elemsA = beamACandidates.toArray();
  elemsB.resize(beamBCandidates.size());
  elemsB = beamBCandidates.toArray();
}

//-----------------------------------------------------------------------
//   computeContacts
//-----------------------------------------------------------------------
void RodContactModel::computeContacts_

    (double &energy,
     double &viscPower,
     Vector &nodeEnergy,
     Vector &nodeStiff,
     MatrixBuilder &mbld,
     const Vector &fint,
     const IdxVector &elementsA,
     const IdxVector &elementsB,
     const Vector &disp,
     const Properties &globdat)
{
  const idx_t nodeCount = shape_->nodeCount();
  const idx_t globalRank = shape_->globalRank();

  energy = 0.;
  viscPower = 0.;
  nodeEnergy = 0.;
  nodeStiff = 0.;

  // energy of one term: half to each rod; of the half of a rod, the shape functions at u (Line2) to its two nodes
  double termEnergy = 0.;
  const auto shareToRod = [&nodeEnergy](const IdxVector &nodes, const double u, const double e)
  {
    nodeEnergy[nodes[0]] += 0.25 * (1. - u) * e;
    nodeEnergy[nodes[1]] += 0.25 * (1. + u) * e;
  };

  // for the time step: a contact spring k adds 2 k |h_i| to node i (h_i: weight of the node in the gap). This is the
  // row sum of its stiffness, so omega^2 is at most the largest nodeStiff / node mass (Gershgorin).
  // At joints, springs are subtracted (see below): there it is only an estimate. Adding them would make the step
  // much too short.
  const auto addStiffness = [&nodeStiff](const IdxVector &nodes, const double u, const double k)
  {
    nodeStiff[nodes[0]] += (1. - u) * k;
    nodeStiff[nodes[1]] += (1. + u) * k;
  };

  // damping: a dashpot c = 2 xi sqrt(k m) next to the spring k, with 1 / m = sum of h_i^2 / m_i over the nodes. The pair
  // never pulls (Schwager, Poeschel 2007): F = max(0, k g + c dg/dt) with the overlap g. The force f of the spring is
  // k g h, so it is scaled. Returns the power lost. Only for the explicit integrators, which give velocity and masses.
  Vector velo;
  Vector invMass;
  const bool damped = damping_ > 0. && StateVector::find(velo, jive::model::STATE1, dofs_, globdat) &&
                      globdat.find(invMass, SolverNames::INVERSE_MASS) && invMass.size() == velo.size();
  const auto addDamping = [&](const Vector &f, const IdxVector &dofs, const double k, const double e)
  {
    const double spring = sqrt(2. * k * e); // k g
    if (!damped || spring <= 0.)
      return 0.;

    double rate = 0.;
    double massSum = 0.;
    for (idx_t i = 0; i < f.size(); i++)
    {
      rate += f[i] / spring * velo[dofs[i]];
      massSum += f[i] / spring * f[i] / spring * invMass[dofs[i]];
    }
    if (massSum <= 0.)
      return 0.;

    const double dashpot = jem::max(-spring, 2. * damping_ * sqrt(k / massSum) * rate);
    f *= 1. + dashpot / spring;
    return dashpot * rate;
  };

  if (verbose_)
  {
    jem::System::debug(myName_) << " > > > > Computing contacts";
    if (mbld.getClass() == NullMatrixBuilder::getType())
      jem::System::debug(myName_) << " without stiffness matrix";
    else
      jem::System::debug(myName_) << " with stiffness matrix";
    jem::System::debug(myName_) << "\n";
  }

  IdxVector nodesA(nodeCount);
  IdxVector nodesB(nodeCount);
  Matrix possA(globalRank, nodeCount);
  Matrix possB(globalRank, nodeCount);
  IdxMatrix dofsA(globalRank, nodeCount);
  IdxMatrix dofsB(globalRank, nodeCount);

  if (!nodeDofsValid_)
    updNodeDofs_();

  double uA = 0; // local coordinates
  double uB = 0;

  // the explicit integrators only need the forces
  const bool tangent = mbld.getClass() != NullMatrixBuilder::getType();

  // segment-to-segment contact: forces and stiffness of the four nodes
  IdxVector dofsAB(2 * nodeCount * globalRank);
  Vector f_contrib(2 * nodeCount * globalRank);
  Matrix k_contrib;
  if (tangent)
    k_contrib.resize(2 * nodeCount * globalRank, 2 * nodeCount * globalRank);

  ArrayBuffer<idx_t> closedA; // elements of the closed contacts
  ArrayBuffer<idx_t> closedB;

  Vector shareA(nodeCount); // joint shares of the nodes against the other element
  Vector shareB(nodeCount);

  // node-to-segment contact between the node nodeS and the point uM of another element, times factor (1 for a
  // normal contact, other values for the joint correction below); false if they do not touch
  Vector f_node(3 * globalRank);
  Matrix k_node;
  if (tangent)
    k_node.resize(3 * globalRank, 3 * globalRank);
  IdxVector dofsNode(3 * globalRank);
  const auto addNodeContact = [&](const double factor, const idx_t nodeS, const Vector &posS, const IdxVector &dofsS,
                                  const IdxVector &nodesM, const Matrix &possM, const IdxMatrix &dofsM, const double uM)
  {
    f_node = 0.;
    k_node = 0.;
    if (!computeNTS_(termEnergy, f_node, k_node, posS, possM, uM))
      return false;

    energy += factor * termEnergy;
    nodeEnergy[nodeS] += 0.5 * factor * termEnergy;
    shareToRod(nodesM, uM, factor * termEnergy);
    nodeStiff[nodeS] += 2. * factor * penaltyNTS_;
    addStiffness(nodesM, uM, factor * penaltyNTS_);

    dofsNode[SliceFromTo(0 * globalRank, 1 * globalRank)] = dofsS;
    dofsNode[SliceFromTo(1 * globalRank, 2 * globalRank)] = dofsM[0];
    dofsNode[SliceFromTo(2 * globalRank, 3 * globalRank)] = dofsM[1];
    viscPower += factor * addDamping(f_node, dofsNode, penaltyNTS_, termEnergy);
    f_node *= factor;
    k_node *= factor;
    fint[dofsNode] += f_node;
    if (tangent)
      mbld.addBlock(dofsNode, dofsNode, k_node);
    return true;
  };

  for (idx_t iContact = 0; iContact < elementsA.size(); iContact++)
  {
    allElems_.getElemNodes(nodesA, elementsA[iContact]);
    allNodes_.getSomeCoords(possA, nodesA);
    allElems_.getElemNodes(nodesB, elementsB[iContact]);
    allNodes_.getSomeCoords(possB, nodesB);

    if (filterBlacklist_(elementsA[iContact], elementsB[iContact]))
    {
      if (verbose_)
        jem::System::debug(myName_) << " > > Skipping contact between elements " << elementsA[iContact] << " and " << elementsB[iContact] << " (blacklisted)\n";
      continue;
    }

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      dofsA[iNode] = nodeDofs_[nodesA[iNode]];
      possA[iNode] += disp[dofsA[iNode]];
      dofsB[iNode] = nodeDofs_[nodesB[iNode]];
      possB[iNode] += disp[dofsB[iNode]];
    }

    findClosestPoints_(uA, uB, possA, possB);

    if (verbose_)
      jem::System::debug(myName_) << " > > Contact detection between elements " << elementsA[iContact] << " and " << elementsB[iContact]
                                  << " at local coordinates " << uA << " and " << uB << "\n     ==} ";

    if (jem::numeric::abs(uA) < 1. && jem::numeric::abs(uB) < 1.) // inside both elements
    {
      f_contrib = 0.;
      k_contrib = 0.;

      const bool closed = computeSTS_(termEnergy, f_contrib, k_contrib, possA, possB, uA, uB);

      if (verbose_)
        jem::System::debug(myName_) << (closed ? "STS contact FOUND\n" : "STS contact not found\n");

      if (!closed)
        continue;

      energy += termEnergy;
      shareToRod(nodesA, uA, termEnergy);
      shareToRod(nodesB, uB, termEnergy);
      addStiffness(nodesA, uA, penaltySTS_);
      addStiffness(nodesB, uB, penaltySTS_);

      dofsAB[SliceFromTo(0 * globalRank, 1 * globalRank)] = dofsA[0];
      dofsAB[SliceFromTo(1 * globalRank, 2 * globalRank)] = dofsA[1];
      dofsAB[SliceFromTo(2 * globalRank, 3 * globalRank)] = dofsB[0];
      dofsAB[SliceFromTo(3 * globalRank, 4 * globalRank)] = dofsB[1];

      viscPower += addDamping(f_contrib, dofsAB, penaltySTS_, termEnergy);
      fint[dofsAB] += f_contrib;
      if (tangent)
        mbld.addBlock(dofsAB, dofsAB, k_contrib);
    }
    else // an end of one element is closest to the other: node-to-segment contact (possibly end to end)
    {
      const bool endOfA = jem::numeric::abs(uA) >= 1.;
      const idx_t iNode = (endOfA ? uA : uB) < 0. ? 0 : 1;

      const bool closed = endOfA ? addNodeContact(1., nodesA[iNode], possA[iNode], dofsA[iNode], nodesB, possB, dofsB, uB)
                                 : addNodeContact(1., nodesB[iNode], possB[iNode], dofsB[iNode], nodesA, possA, dofsA, uA);

      if (verbose_)
        jem::System::debug(myName_) << (closed ? "NTS contact FOUND\n" : "NTS contact not found\n");

      if (!closed)
        continue;
    }

    // Joint correction. At a node inside a rod, both elements find the contact at that node: 2 springs. At a joint of
    // n elements all n find it. So each element pair subtracts (n - 2) / n of the node's spring, and a joint is no
    // stiffer than a node inside a rod, however many rods meet there. Only the pairs that are evaluated count.
    for (idx_t i = 0; i < nodeCount; i++)
    {
      shareA[i] = getJointShare_(nodesA[i], elementsB[iContact]);
      shareB[i] = getJointShare_(nodesB[i], elementsA[iContact]);
    }

    for (idx_t iA = 0; iA < nodeCount; iA++)
      if (shareA[iA] > 0.)
      {
        addNodeContact(-shareA[iA], nodesA[iA], possA[iA], dofsA[iA], nodesB, possB, dofsB, getClosestPoint_(possA[iA], possB));
      }
    for (idx_t iB = 0; iB < nodeCount; iB++)
      if (shareB[iB] > 0.)
      {
        addNodeContact(-shareB[iB], nodesB[iB], possB[iB], dofsB[iB], nodesA, possA, dofsA, getClosestPoint_(possB[iB], possA));
      }
    // the contact between two joint nodes was subtracted twice (from each node): add it back
    for (idx_t iA = 0; iA < nodeCount; iA++)
      for (idx_t iB = 0; iB < nodeCount; iB++)
        if (shareA[iA] * shareB[iB] > 0.)
          addNodeContact(shareA[iA] * shareB[iB], nodesA[iA], possA[iA], dofsA[iA], nodesB, possB, dofsB,
                       iB == 0 ? -1. : 1.);

    closedA.pushBack(elementsA[iContact]);
    closedB.pushBack(elementsB[iContact]);
  } // end of loop over contacts

  // kept for output without a new search; replaced, so that asking twice does not count a contact twice
  contactsA_.swap(closedA);
  contactsB_.swap(closedB);

  if (verbose_)
    jem::System::debug(myName_) << " > > > > Done computing contacts\n";
}

//-----------------------------------------------------------------------
//   computeBlacklist_
//-----------------------------------------------------------------------
void RodContactModel::computeBlacklist_

    (const IdxVector &elementsA,
     const IdxVector &elementsB,
     const Vector &disp)

{
  const idx_t nodeCount = shape_->nodeCount();
  const idx_t globalRank = shape_->globalRank();

  ArrayBuffer<idx_t> blacklistA;
  ArrayBuffer<idx_t> blacklistB;

  if (verbose_)
  {
    jem::System::debug(myName_) << " > > > > Building contact blacklist\n";
  }

  IdxVector nodesA(nodeCount);
  IdxVector nodesB(nodeCount);
  Matrix possA(globalRank, nodeCount);
  Matrix possB(globalRank, nodeCount);
  IdxMatrix dofsA(globalRank, nodeCount);
  IdxMatrix dofsB(globalRank, nodeCount);

  double uA = 0; // local coordinates
  double uB = 0;

  Vector f_contrib(0);
  Matrix k_contrib(0, 0);
  double energy = 0.; // output of the contact terms, not used here (their force contributions are empty)

  for (idx_t iContact = 0; iContact < elementsA.size(); iContact++)
  {
    allElems_.getElemNodes(nodesA, elementsA[iContact]);
    allNodes_.getSomeCoords(possA, nodesA);
    allElems_.getElemNodes(nodesB, elementsB[iContact]);
    allNodes_.getSomeCoords(possB, nodesB);

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      dofs_->getDofIndices(dofsA[iNode], nodesA[iNode], IdxVector({0, 1, 2}));
      possA[iNode] += disp[dofsA[iNode]];
      dofs_->getDofIndices(dofsB[iNode], nodesB[iNode], IdxVector({0, 1, 2}));
      possB[iNode] += disp[dofsB[iNode]];
    }

    findClosestPoints_(uA, uB, possA, possB);

    if (verbose_)
      jem::System::debug(myName_) << " > > Contact detection between elements " << elementsA[iContact] << " and " << elementsB[iContact]
                                  << " at local coordinates " << uA << " and " << uB << " ==} ";

    // same contact types as in computeContacts_; the empty force vectors only ask whether the contact is closed
    bool closed;
    if (jem::numeric::abs(uA) < 1. && jem::numeric::abs(uB) < 1.)
      closed = computeSTS_(energy, f_contrib, k_contrib, possA, possB, uA, uB);
    else if (jem::numeric::abs(uA) >= 1.)
      closed = computeNTS_(energy, f_contrib, k_contrib, possA[uA < 0. ? 0 : 1], possB, uB);
    else
      closed = computeNTS_(energy, f_contrib, k_contrib, possB[uB < 0. ? 0 : 1], possA, uA);

    if (verbose_)
      jem::System::debug(myName_) << (closed ? "CONTACT\n" : "NO contact\n");

    if (closed)
    {
      blacklistA.pushBack(elementsA[iContact]);
      blacklistB.pushBack(elementsB[iContact]);
    }
  } // end of loop over contacts

  // both ways: every element gets the list of the others
  IdxVector counts(allElems_.size());
  counts = 0;
  for (idx_t i = 0; i < blacklistA.size(); i++)
  {
    counts[blacklistA[i]]++;
    counts[blacklistB[i]]++;
  }
  blacklist_.resize(max(counts), allElems_.size());
  blacklist_ = -1;
  counts = 0;
  for (idx_t i = 0; i < blacklistA.size(); i++)
  {
    blacklist_(counts[blacklistA[i]]++, blacklistA[i]) = blacklistB[i];
    blacklist_(counts[blacklistB[i]]++, blacklistB[i]) = blacklistA[i];
  }

  if (verbose_)
  {
    jem::System::debug(myName_) << " > > > > Done computing blacklist\n";
    jem::System::debug(myName_) << " > > blacklisted elements A: " << blacklistA.toArray() << "\n";
    jem::System::debug(myName_) << " > > blacklisted elements B: " << blacklistB.toArray() << "\n";
  }
}

//-----------------------------------------------------------------------
//   filterBlacklist_
//-----------------------------------------------------------------------
bool RodContactModel::filterBlacklist_

    (const idx_t elementA,
     const idx_t elementB) const

{
  for (idx_t k = 0; k < blacklist_.size(0) && blacklist_(k, elementA) >= 0; k++)
    if (blacklist_(k, elementA) == elementB)
      return true;

  return false;
}

//-----------------------------------------------------------------------
//   findClosestPoints
//-----------------------------------------------------------------------
void RodContactModel::findClosestPoints_

    (double &uA,
     double &uB,
     const Matrix &possA,
     const Matrix &possB) const
{
  Vector bA(shape_->globalRank());
  Vector bB(shape_->globalRank());
  Vector tA(shape_->globalRank());
  Vector tB(shape_->globalRank());

  switch (shape_->nodeCount())
  {
  case 2:
  {
    bA = possA(ALL, 1) + possA(ALL, 0);
    bB = possB(ALL, 1) + possB(ALL, 0);
    tA = possA(ALL, 1) - possA(ALL, 0);
    tB = possB(ALL, 1) - possB(ALL, 0);

    // closest points of the two lines (Wriggers/Zavarise 1997), if they are not parallel
    const double lengths = dotProduct(tA, tA) * dotProduct(tB, tB);
    const double det = lengths - dotProduct(tB, tA) * dotProduct(tB, tA);
    if (det > 1e-12 * lengths)
    {
      uA = -1. * dotProduct(bB - bA, tB * dotProduct(tB, tA) - tA * dotProduct(tB, tB)) / det;
      uB = +1. * dotProduct(bB - bA, tA * dotProduct(tB, tA) - tB * dotProduct(tA, tA)) / det;

      if (jem::numeric::abs(uA) < 1. && jem::numeric::abs(uB) < 1.)
        return;
    }

    // else the smallest distance is at an end of one of the elements (Meier, Popp, Wall 2016, Sect. 5)
    Vector pM(shape_->globalRank());
    Vector uVec(1);
    double smallest = std::numeric_limits<double>::infinity();
    for (idx_t iEnd : {0, 1})
    {
      const double uEnd = iEnd == 0 ? -1. : 1.;

      // end of A against B
      double u = getClosestPoint_(possA[iEnd], possB);
      uVec[0] = u;
      shape_->getGlobalPoint(pM, uVec, possB);
      double distance = norm2(possA[iEnd] - pM);
      if (distance < smallest)
      {
        smallest = distance;
        uA = uEnd;
        uB = u;
      }

      // end of B against A
      u = getClosestPoint_(possB[iEnd], possA);
      uVec[0] = u;
      shape_->getGlobalPoint(pM, uVec, possA);
      distance = norm2(possB[iEnd] - pM);
      if (distance < smallest)
      {
        smallest = distance;
        uA = u;
        uB = uEnd;
      }
    }
    break;
  }

  case 3:
    /* LATER quadratic Elements */
    throw jem::Error(JEM_FUNC, "Quadratic Elements not implemented yet");
    break;

  case 4:
    /* LATER cubic Elements */
    throw jem::Error(JEM_FUNC, "Cubic Elements not implemented yet");
    break;

  default:
    throw jem::Error(JEM_FUNC, "Invalid number of nodes in the element");
  }
}

//-----------------------------------------------------------------------
//   getClosestPoint_
//-----------------------------------------------------------------------
double RodContactModel::getClosestPoint_

    (const Vector &posS,
     const Matrix &possM) const
{
  Vector bM(shape_->globalRank());
  Vector tM(shape_->globalRank());

  switch (shape_->nodeCount())
  {
  case 2:
    bM = possM(ALL, 1) + possM(ALL, 0);
    tM = possM(ALL, 1) - possM(ALL, 0);

    return jem::max(-1., jem::min((2 * dotProduct(posS, tM) - dotProduct(tM, bM)) / dotProduct(tM, tM), 1.));
    break;

  case 3:
    /* LATER quadratic Elements */
    throw jem::Error(JEM_FUNC, "Quadratic Elements not implemented yet");
    break;

  case 4:
    /* LATER cubic Elements */
    throw jem::Error(JEM_FUNC, "Cubic Elements not implemented yet");
    break;

  default:
    throw jem::Error(JEM_FUNC, "Invalid number of nodes in the element");
  }
}

//-----------------------------------------------------------------------
//   computeSTS_
//-----------------------------------------------------------------------
bool RodContactModel::computeSTS_

    (double &energy,
     Vector &f_contrib,
     Matrix &k_contrib,
     const Matrix &possA,
     const Matrix &possB,
     const double uA,
     const double uB) const
{
  const idx_t nodeCount = shape_->nodeCount();
  const idx_t globalRank = shape_->globalRank();

  energy = 0.;

  Vector pA(globalRank); // positions
  Vector pB(globalRank);

  shape_->getGlobalPoint(pA, Vector({uA}), possA);
  shape_->getGlobalPoint(pB, Vector({uB}), possB);

  double distance = norm2(pB - pA);

  if (jem::isTiny(distance))
    return false; // LATER find a different solution for complete interpenetration!

  if (distance > 2. * radius_)
    return false;

  if (f_contrib.size() == 0)
    return true;

  Vector contact_normal(globalRank);
  Vector N_A(nodeCount); // shape functions
  Vector N_B(nodeCount);
  Vector dN_A(nodeCount); // shape function gradients
  Vector dN_B(nodeCount);
  Vector ddN_A(nodeCount); // shape function second gradients
  Vector ddN_B(nodeCount);
  Matrix H_A(globalRank, globalRank * nodeCount); // shape function matrix
  Matrix H_B(globalRank, globalRank * nodeCount);
  Matrix H_tilde(globalRank, globalRank * nodeCount * 2); // composed shape function matrix

  contact_normal = (pB - pA) / distance;
  shape_->evalShapeGradGrads(N_A, dN_A, ddN_A, Vector({uA}));
  shape_->evalShapeGradGrads(N_B, dN_B, ddN_B, Vector({uB}));

  for (idx_t iNode = 0; iNode < nodeCount; iNode++)
  {
    H_A(ALL, SliceFromTo(iNode * globalRank, (iNode + 1) * globalRank)) = N_A[iNode] * eye(globalRank);
    H_B(ALL, SliceFromTo(iNode * globalRank, (iNode + 1) * globalRank)) = N_B[iNode] * eye(globalRank);
  }
  H_tilde(ALL, SliceTo(globalRank * nodeCount)) = -1. * H_A;
  H_tilde(ALL, SliceFrom(globalRank * nodeCount)) = H_B;

  energy = 0.5 * penaltySTS_ * (distance - 2. * radius_) * (distance - 2. * radius_);
  f_contrib += penaltySTS_ * (distance - 2. * radius_) * matmul(H_tilde.transpose(), contact_normal);

  if (k_contrib.size(0) == 0)
    return true;

  Vector dpA(globalRank); // positions gradients
  Vector dpB(globalRank);
  Vector ddpA(globalRank); // positions second gradients
  Vector ddpB(globalRank);
  Matrix dH_A(globalRank, globalRank * nodeCount); // shape function gradient matrix
  Matrix dH_B(globalRank, globalRank * nodeCount);

  Matrix H_hat(globalRank * 2, globalRank * nodeCount * 2);  // composed shape function matrix
  Matrix dH_hat(globalRank * 2, globalRank * nodeCount * 2); // composed shape function gradient matrix

  Matrix A(2, 2);
  Matrix B(2, 2 * globalRank);
  Matrix C(2, 2 * globalRank);
  Matrix D(2, 2 * nodeCount * globalRank);
  Matrix E(2 * nodeCount * globalRank, 2 * nodeCount * globalRank);
  // Matrix F(2 * nodeCount * globalRank, 2 * nodeCount * globalRank);
  Matrix G(2 * nodeCount * globalRank, 2 * nodeCount * globalRank);

  dpA = matmul(possA, dN_A);
  dpB = matmul(possB, dN_B);
  ddpA = matmul(possA, ddN_A);
  ddpB = matmul(possB, ddN_B);

  for (idx_t iNode = 0; iNode < nodeCount; iNode++)
  {
    dH_A(ALL, SliceFromTo(iNode * globalRank, (iNode + 1) * globalRank)) = dN_A[iNode] * eye(globalRank);
    dH_B(ALL, SliceFromTo(iNode * globalRank, (iNode + 1) * globalRank)) = dN_B[iNode] * eye(globalRank);
  }

  H_hat = 0.;
  dH_hat = 0.;

  H_hat(SliceTo(globalRank), SliceTo(globalRank * nodeCount)) = H_A;
  H_hat(SliceFrom(globalRank), SliceFrom(globalRank * nodeCount)) = H_B;
  dH_hat(SliceTo(globalRank), SliceTo(globalRank * nodeCount)) = dH_A;
  dH_hat(SliceFrom(globalRank), SliceFrom(globalRank * nodeCount)) = dH_B;

  A(0, 0) = -1. * dotProduct(dpA, dpA) + dotProduct(pB - pA, ddpA);
  A(0, 1) = dotProduct(dpB, dpA);
  A(1, 0) = -1. * dotProduct(dpA, dpB);
  A(1, 1) = dotProduct(dpB, dpB) - dotProduct(pB - pA, ddpB);

  B(0, SliceTo(globalRank)) = dpA;
  B(0, SliceFrom(globalRank)) = -1. * dpA;
  B(1, SliceTo(globalRank)) = dpB;
  B(1, SliceFrom(globalRank)) = -1. * dpB;

  C = 0.;
  C(0, SliceTo(globalRank)) = -1. * (pB - pA);
  C(1, SliceFrom(globalRank)) = -1. * (pB - pA);

  D = matmul(jem::numeric::inverse(A), Matrix(matmul(B, H_hat) + matmul(C, dH_hat)));

  E(SliceTo(globalRank * nodeCount), ALL) = -1. * matmul(matmul(dH_A.transpose(), contact_normal), D(0, ALL));
  E(SliceFrom(globalRank * nodeCount), ALL) = matmul(matmul(dH_B.transpose(), contact_normal), D(1, ALL));

  if (norm2(ddpA) + norm2(ddpB) > 1e-12)
  {
    // LATER implement 'F' for higher order elements
    throw jem::Error(JEM_FUNC, "higher order elements not implemented yet");
  }

  G = matmul(
          matmul(Matrix(H_tilde.transpose() + matmul(D(1, ALL), dpB) - matmul(D(0, ALL), dpA)),
                 Matrix(eye(globalRank) - matmul(contact_normal, contact_normal))),
          Matrix(H_tilde + matmul(D(1, ALL), dpB).transpose() - matmul(D(0, ALL), dpA).transpose())) /
      distance;

  k_contrib += penaltySTS_ * matmul(matmul(H_tilde.transpose(), matmul(contact_normal, contact_normal)), H_tilde);
  k_contrib += penaltySTS_ * (distance - 2. * radius_) * (E + E.transpose() + G);

  return true;
}

//-----------------------------------------------------------------------
//   computeNTS_
//-----------------------------------------------------------------------
bool RodContactModel::computeNTS_

    (double &energy,
     Vector &f_contrib,
     Matrix &k_contrib,
     const Vector &possS,
     const Matrix &possM,
     const double uM) const
{
  const idx_t globalRank = shape_->globalRank();

  energy = 0.;

  Vector pM(globalRank); // position

  shape_->getGlobalPoint(pM, Vector({uM}), possM);

  double distance = norm2(pM - possS);

  if (jem::isTiny(distance))
    return false; // LATER find a different solution for complete interpenetration!

  if (distance > 2. * radius_)
    return false;

  if (f_contrib.size() == 0)
    return true;

  // Wriggers/Simo 1985
  Vector n(globalRank);
  Vector Ns(3 * globalRank);
  n = (possS - pM) / distance;
  Ns[SliceTo(globalRank)] = n;
  Ns[SliceFromTo(globalRank, 2 * globalRank)] = -.5 * (1. - uM) * n; // change since uM is in [-1,1] and not [0,1]
  Ns[SliceFrom(2 * globalRank)] = -.5 * (1. + uM) * n;

  energy = 0.5 * penaltyNTS_ * (distance - 2. * radius_) * (distance - 2. * radius_);
  f_contrib += penaltyNTS_ * (distance - 2. * radius_) * Ns;

  if (k_contrib.size(0) == 0)
    return true;

  Vector t(globalRank);
  Vector Ts(3 * globalRank);
  Vector N(3 * globalRank);
  t = (possM[1] - possM[0]) / norm2(possM[1] - possM[0]);

  Ts[SliceTo(globalRank)] = t;
  Ts[SliceFromTo(globalRank, 2 * globalRank)] = -.5 * (1. - uM) * t;
  Ts[SliceFrom(2 * globalRank)] = -.5 * (1. + uM) * t;

  N[SliceTo(globalRank)] = 0.;
  N[SliceFromTo(globalRank, 2 * globalRank)] = -1. * n;
  N[SliceFrom(2 * globalRank)] = n;

  if (jem::numeric::abs(uM) < 1.)
  {
    k_contrib += penaltyNTS_ * (matmul(Ns, Ns) - (distance - 2. * radius_) / norm2(possM[1] - possM[0]) * (matmul(N, Ts) + matmul(Ts, N) + (distance - 2. * radius_) / norm2(possM[1] - possM[0]) * matmul(N, N)));
  }
  else // at an end of the main element: a spring between two nodes
  {
    const auto partS = SliceTo(globalRank);
    const auto partM = uM < 0. ? SliceFromTo(globalRank, 2 * globalRank) : SliceFromTo(2 * globalRank, 3 * globalRank);
    Matrix lateral(globalRank, globalRank); // stiffness across the spring: its force turns with it
    lateral = (distance - 2. * radius_) / distance * (eye(globalRank) - matmul(n, n));

    k_contrib += penaltyNTS_ * matmul(Ns, Ns);
    k_contrib(partS, partS) += penaltyNTS_ * lateral;
    k_contrib(partM, partM) += penaltyNTS_ * lateral;
    k_contrib(partS, partM) -= penaltyNTS_ * lateral;
    k_contrib(partM, partS) -= penaltyNTS_ * lateral;
  }

  return true;
}

//-----------------------------------------------------------------------
//   nodeInRod_
//-----------------------------------------------------------------------
bool RodContactModel::nodeInRod_(const idx_t inode, const idx_t iRod) const
{
  for (idx_t k = 0; k < nodeElems_.size(0) && nodeElems_(k, inode) >= 0; k++)
    if (elemRod_[nodeElems_(k, inode)] == iRod)
      return true;

  return false;
}

//-----------------------------------------------------------------------
//   getJointShare_
//-----------------------------------------------------------------------
double RodContactModel::getJointShare_(const idx_t inode, const idx_t jElem) const
{
  if (nodeElems_.size(0) < 3 || nodeElems_(2, inode) < 0)
    return 0.; // fewer than three elements: not a joint

  idx_t paired = 0;
  for (idx_t k = 0; k < nodeElems_.size(0) && nodeElems_(k, inode) >= 0; k++)
    if (isPaired_(nodeElems_(k, inode), jElem))
      paired++;

  return paired > 2 ? (paired - 2.) / paired : 0.;
}

//-----------------------------------------------------------------------
//   isPaired_
//-----------------------------------------------------------------------
bool RodContactModel::isPaired_(const idx_t iElem, const idx_t jElem) const
{
  // the same rules as in findPossibleElements_ and computeContacts_
  return !elemTouchesRod_(iElem, elemRod_[jElem]) && !elemTouchesRod_(jElem, elemRod_[iElem]) &&
         !filterBlacklist_(iElem, jElem);
}

//-----------------------------------------------------------------------
//   elemTouchesRod_
//-----------------------------------------------------------------------
bool RodContactModel::elemTouchesRod_(const idx_t iElem, const idx_t iRod) const
{
  for (idx_t i = 0; i < elemNodes_.size(0); i++)
    if (nodeInRod_(elemNodes_(i, iElem), iRod))
      return true;

  return false;
}

//-----------------------------------------------------------------------
//   updNodeDofs_
//-----------------------------------------------------------------------
void RodContactModel::updNodeDofs_() const
{
  const idx_t globalRank = shape_->globalRank();
  const IdxVector types(jem::iarray(globalRank));
  IdxVector idofs(globalRank);

  // columns of nodes outside the rods stay unused
  nodeDofs_.resize(globalRank, allNodes_.size());
  nodeDofs_ = -1;

  for (idx_t iRod = 0; iRod < rodNodes_.size(); iRod++)
    for (idx_t inode : rodNodes_[iRod])
    {
      dofs_->getDofIndices(idofs, inode, types);
      nodeDofs_[inode] = idofs;
    }

  nodeDofsValid_ = true;
}

void RodContactModel::invalidateNodeDofs_()
{
  nodeDofsValid_ = false;
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------
Ref<Model> RodContactModel::makeNew

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat)
{
  return newInstance<RodContactModel>(name, conf, props, globdat);
}

// ---------------------------------------------------------------------
//   declare
// ---------------------------------------------------------------------
void RodContactModel::declare()
{
  using jive::model::ModelFactory;

  ModelFactory::declare(RodContactModel::TYPE_NAME, &RodContactModel::makeNew);
}
