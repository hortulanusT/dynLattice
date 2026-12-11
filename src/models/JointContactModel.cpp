/**
 * @file JointContactModel.cpp
 * @author Til Gärtner
 * @brief Implementation of contact model for spherical joint interactions
 */

#include "models/JointContactModel.h"
#include <jem/base/ClassTemplate.h>

#include "utils/SolverNames.h"
#include "utils/testing.h"

using jem::newInstance;

JEM_DEFINE_CLASS(JointContactModel);

//=======================================================================
//   class JointContactModel
//=======================================================================

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------
const char *JointContactModel::TYPE_NAME = "JointContact";
const char *JointContactModel::PENALTY_PROP = "penalty";
const char *JointContactModel::RADIUS_PROP = "radius";
const char *JointContactModel::VERBOSE_PROP = "verbose";

//-----------------------------------------------------------------------
//   constructor
//-----------------------------------------------------------------------
JointContactModel::JointContactModel

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat) : Model(name)
{
  using jive::implict::PropNames;

  jem::System::warn() << myName_ << " : " << TYPE_NAME
                      << " is deprecated and will be removed in a future version. RodContact includes the contact "
                         "between joints, so delete this model from the input.\n";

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
  String jointNames = "points"; // LATER make more general
  Assignable<ElementGroup> joints = ElementGroup::get(jointNames, allElems_, globdat, getContext());
  jointList_.resize(joints.getNodeIndices().size());
  jointList_ = joints.getNodeIndices();

  // get the penalty parameter
  myProps.get(penalty_, PENALTY_PROP);
  myConf.set(PENALTY_PROP, penalty_);

  // get the radius
  myProps.get(radius_, RADIUS_PROP);
  myConf.set(RADIUS_PROP, radius_);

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
bool JointContactModel::takeAction

    (const String &action,
     const Properties &params,
     const Properties &globdat)
{
  using jive::model::ActionParams;
  using jive::model::Actions;
  using jive::model::StateVector;

  if (action == Actions::GET_MATRIX0 || action == Actions::GET_INT_VECTOR)
  {
    Ref<MatrixBuilder> mbld;
    Vector fint;
    Vector disp;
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
      findContacts_(disp);
    }

    if (contactsA_.size() == 0) // skip the computation if no actual contact possible
    {
      return true;
    }

    // Compute the contact effects
    computeContacts_(contactEnergy_, nodeEnergy_, nodeStiff_, *mbld, fint, contactsA_.toArray(), contactsB_.toArray(), disp);

    return true;
  }

  if (action == SolverNames::GET_CONTACT_STIFFNESS)
  {
    // of the last force evaluation; the same value for all directions of a node
    Vector stiff;
    params.get(stiff, SolverNames::CONTACT_STIFFNESS);
    IdxVector idofs(allNodes_.rank());

    // (nodes added after this model, e.g. by SpringMass, are not in contact)
    for (idx_t inode = 0; inode < nodeStiff_.size(); inode++)
      if (nodeStiff_[inode] > 0.)
      {
        dofs_->getDofIndices(idofs, inode, IdxVector({0, 1, 2}));
        for (idx_t idof : idofs)
          stiff[idof] += nodeStiff_[inode];
      }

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
      Vector nodeEnergy(allNodes_.size());
      Vector nodeStiff(allNodes_.size());
      computeContacts_(energy, nodeEnergy, nodeStiff, *mbld, fint, contactsA_.toArray(), contactsB_.toArray(), disp);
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
void JointContactModel::findContacts_

    (const Vector &disp)
{
  contactsA_.clear();
  contactsB_.clear();

  const idx_t rank = allNodes_.rank();
  const idx_t jointCount = jointList_.size();
  const IdxVector transTypes({0, 1, 2});

  // current position and displacement of every joint, computed once per
  // search instead of once per joint pair
  Matrix jointPos(rank, jointCount);
  Matrix jointDisp(rank, jointCount);
  IdxVector dofs(rank);

  for (idx_t ijoint = 0; ijoint < jointCount; ijoint++)
  {
    dofs_->getDofIndices(dofs, jointList_[ijoint], transTypes);
    allNodes_.getNodeCoords(jointPos[ijoint], jointList_[ijoint]);
    jointDisp[ijoint] = disp[dofs];
    jointPos[ijoint] += jointDisp[ijoint];
  }

  // iterate through the joints
  for (idx_t ijointA = 0; ijointA < jointCount - 1; ijointA++)
  {
    const Vector posA = jointPos[ijointA];
    const Vector dispA = jointDisp[ijointA];

    for (idx_t ijointB = ijointA + 1; ijointB < jointCount; ijointB++)
    {
      const Vector posB = jointPos[ijointB];
      const Vector dispB = jointDisp[ijointB];

      // check if the nodes are in contact
      // only consider nodes that were not in contact in the undeformed configuration
      if (norm2(posA - posB) <= 2 * radius_ && norm2(posA - dispA - (posB - dispB)) > 2 * radius_)
      {
        contactsA_.pushBack(jointList_[ijointA]);
        contactsB_.pushBack(jointList_[ijointB]);
      }
    }
  }

  if (verbose_)
  {
    if (contactsA_.size() > 0)
      jem::System::debug(myName_) << " > > > Found contacts between joints " << contactsA_.toArray() << " and " << contactsB_.toArray() << "\n";
    else
      jem::System::debug(myName_) << " > > > No contacts found\n";
  }
}

//-----------------------------------------------------------------------
//   computeContacts
//-----------------------------------------------------------------------
void JointContactModel::computeContacts_

    (double &energy,
     Vector &nodeEnergy,
     Vector &nodeStiff,
     MatrixBuilder &mbld,
     const Vector &fint,
     const IdxVector &nodesA,
     const IdxVector &nodesB,
     const Vector &disp)

{
  double pairEnergy = 0.;

  energy = 0.;
  nodeEnergy = 0.;
  nodeStiff = 0.;

  IdxVector dofsA(allNodes_.rank());
  IdxVector dofsB(allNodes_.rank());
  Vector posA(allNodes_.rank());
  Vector posB(allNodes_.rank());
  Matrix contactStiffness(allNodes_.rank() * 2, allNodes_.rank() * 2);
  Vector contactForce(allNodes_.rank() * 2);

  for (idx_t iContact = 0; iContact < nodesA.size(); iContact++)
  {
    // get the dofs
    // LATER make the Dofs more flexible and general
    dofs_->getDofIndices(dofsA, nodesA[iContact], IdxVector({0, 1, 2}));
    dofs_->getDofIndices(dofsB, nodesB[iContact], IdxVector({0, 1, 2}));

    // get the positions of the nodes
    allNodes_.getNodeCoords(posA, nodesA[iContact]);
    allNodes_.getNodeCoords(posB, nodesB[iContact]);

    // add the displacements to get the current positions
    posA += disp[dofsA];
    posB += disp[dofsB];

    // compute the contact
    computeContact_(pairEnergy, contactStiffness, contactForce, posA, posB);

    // half of the energy to each joint node
    energy += pairEnergy;
    nodeEnergy[nodesA[iContact]] += 0.5 * pairEnergy;
    nodeEnergy[nodesB[iContact]] += 0.5 * pairEnergy;

    // for the time step, as in RodContactModel: a spring between two nodes counts 2 k at each
    nodeStiff[nodesA[iContact]] += 2. * penalty_;
    nodeStiff[nodesB[iContact]] += 2. * penalty_;

    if (verbose_)
    {
      jem::System::debug(myName_) << " > > Contact between joints " << nodesA[iContact] << " and " << nodesB[iContact] << "\n";
      jem::System::debug(myName_) << "     resulting force: " << contactForce[jem::SliceTo(3)] << "\n";
    }

    // add the contact forces to the internal forces
    fint[dofsA] += contactForce[jem::SliceTo(3)];
    fint[dofsB] += contactForce[jem::SliceFrom(3)];

    // add the contact stiffness to the matrix
    mbld.addBlock(dofsA, dofsA, contactStiffness(jem::SliceTo(3), jem::SliceTo(3)));
    mbld.addBlock(dofsA, dofsB, contactStiffness(jem::SliceTo(3), jem::SliceFrom(3)));
    mbld.addBlock(dofsB, dofsA, contactStiffness(jem::SliceFrom(3), jem::SliceTo(3)));
    mbld.addBlock(dofsB, dofsB, contactStiffness(jem::SliceFrom(3), jem::SliceFrom(3)));
  }
}

//-----------------------------------------------------------------------
//   computeContact
//-----------------------------------------------------------------------
void JointContactModel::computeContact_

    (double &energy,
     Matrix contactStiffness,
     Vector contactForce,
     Vector posA,
     Vector posB)
{
  // compute the contact force
  Vector normal = Vector(posB - posA);
  normal /= norm2(normal);
  Vector force(penalty_ * (2. * radius_ - norm2(posA - posB)) * normal);

  // penalty energy 1/2 k g^2 with the gap g = |posA - posB| - 2 r
  energy = 0.5 * penalty_ * (2. * radius_ - norm2(posA - posB)) * (2. * radius_ - norm2(posA - posB));

  // compute the contact stiffness
  contactStiffness(jem::SliceTo(3), jem::SliceTo(3)) = penalty_ * matmul(normal, normal);
  contactStiffness(jem::SliceFrom(3), jem::SliceFrom(3)) = penalty_ * matmul(normal, normal);
  contactStiffness(jem::SliceTo(3), jem::SliceFrom(3)) = -penalty_ * matmul(normal, normal);
  contactStiffness(jem::SliceFrom(3), jem::SliceTo(3)) = -penalty_ * matmul(normal, normal);

  // set the contact force (internal force, repulsive: M a = fext - fint pushes A away from B)
  contactForce[jem::SliceTo(3)] = force;
  contactForce[jem::SliceFrom(3)] = -force;
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------
Ref<Model> JointContactModel::makeNew

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat)
{
  return newInstance<JointContactModel>(name, conf, props, globdat);
}

// ---------------------------------------------------------------------
//   declare
// ---------------------------------------------------------------------
void JointContactModel::declare()
{
  using jive::model::ModelFactory;

  ModelFactory::declare(JointContactModel::TYPE_NAME, &JointContactModel::makeNew);
}
