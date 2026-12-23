/**
 * @file PlateContactModel.cpp
 * @author Til Gärtner
 * @brief Implementation of PlateContactModel class
 */

#include "models/PlateContactModel.h"
#include "models/SpecialCosseratRodModel.h"
#include "utils/SolverNames.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/IllegalInputException.h>
#include <jem/base/System.h>
#include <jem/util/ArrayBuffer.h>
#include <jem/util/Event.h>
#include <jive/fem/ElementGroup.h>
#include <jive/fem/ElementSet.h>
#include <jive/fem/NodeGroup.h>
#include <jive/model/Actions.h>
#include <jive/model/ModelFactory.h>
#include <jive/model/StateVector.h>
#include <jive/util/Globdat.h>
#include <jive/util/XTable.h>

using jem::ALL;
using jem::newInstance;
using jem::util::ArrayBuffer;
using jive::Matrix;
using jive::StringVector;
using jive::fem::ElementGroup;
using jive::fem::ElementSet;
using jive::fem::NodeGroup;
using jive::model::ActionParams;
using jive::model::Actions;
using jive::model::StateVector;
using jive::util::Globdat;
using jive::util::XTable;

JEM_DEFINE_CLASS(PlateContactModel);

//=======================================================================
//   class PlateContactModel
//=======================================================================

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------
const char *PlateContactModel::TYPE_NAME = "PlateContact";
const char *PlateContactModel::PLATES_PROP = "plates";
const char *PlateContactModel::RODS_PROP = "rods";
const char *PlateContactModel::RADIUS_PROP = "radius";
const char *PlateContactModel::DOF_PROP = "dof";
const char *PlateContactModel::OFFSET_PROP = "offset";
const char *PlateContactModel::PENALTY_PROP = "penalty";

//-----------------------------------------------------------------------
//   constructor
//-----------------------------------------------------------------------
PlateContactModel::PlateContactModel

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat) : Model(name)
{
  Properties myProps = props.findProps(myName_);
  Properties myConf = conf.makeProps(myName_);
  StringVector plateNames;
  String rods = "beams"; // all lines of a Gmsh mesh

  allNodes_ = NodeSet::get(globdat, getContext());
  dofs_ = DofSpace::get(globdat, getContext());
  cons_ = Constraints::get(dofs_, globdat);

  myProps.get(radius_, RADIUS_PROP);
  myConf.set(RADIUS_PROP, radius_);

  // the nodes of the rods
  myProps.find(rods, RODS_PROP);
  myConf.set(RODS_PROP, rods);
  Assignable<ElementSet> allElems = ElementSet::get(globdat, getContext());
  IdxVector isRodNode(allNodes_.size());
  isRodNode = 0;
  isRodNode[ElementGroup::get(rods, allElems, globdat, getContext()).getNodeIndices()] = 1;

  myProps.get(plateNames, PLATES_PROP);
  myConf.set(PLATES_PROP, plateNames);
  plates_.resize(plateNames.size());
  for (idx_t iPlate = 0; iPlate < plateNames.size(); iPlate++)
  {
    plates_[iPlate].name = plateNames[iPlate];
    initPlate_(plates_[iPlate], myConf.makeProps(plateNames[iPlate]), myProps.getProps(plateNames[iPlate]),
               isRodNode, globdat);
  }

  // the cached dofs depend on the numbering of the DofSpace
  dofsValid_ = false;
  jem::util::connect(dofs_->newSizeEvent, this, &PlateContactModel::invalidateDofs_);
  jem::util::connect(dofs_->newOrderEvent, this, &PlateContactModel::invalidateDofs_);

  energy_ = 0.;
  nodeEnergy_.resize(allNodes_.size());
  nodeEnergy_ = 0.;
}

//-----------------------------------------------------------------------
//   takeAction
//-----------------------------------------------------------------------
bool PlateContactModel::takeAction

    (const String &action,
     const Properties &params,
     const Properties &globdat)
{
  if (action == Actions::GET_MATRIX0 || action == Actions::GET_INT_VECTOR)
  {
    Ref<MatrixBuilder> mbld;
    Vector fint;
    Vector disp;

    if (action == Actions::GET_MATRIX0)
      params.get(mbld, ActionParams::MATRIX0);
    params.get(fint, ActionParams::INT_VECTOR);
    StateVector::get(disp, dofs_, globdat);

    computeContacts_(mbld, fint, disp);

    return true;
  }

  if (action == SolverNames::GET_CONTACT_STIFFNESS)
  {
    // of the last force evaluation (none yet: no contact)
    Vector stiff;
    params.get(stiff, SolverNames::CONTACT_STIFFNESS);
    if (dofStiff_.size() == stiff.size())
      stiff += dofStiff_;

    return true;
  }

  if (action == Actions::GET_TABLE)
  {
    Ref<XTable> table;
    Vector weights;
    String name;

    params.get(table, ActionParams::TABLE);
    params.get(weights, ActionParams::TABLE_WEIGHTS);
    params.get(name, ActionParams::TABLE_NAME);

    if (table->getRowItems() != allNodes_.getData())
      return false;

    // added to the values of the other models; the same weights as in RodContactModel
    if (name == "contactEnergy" || name == "potentialEnergy")
    {
      const idx_t jCol = table->addColumn(name);

      for (idx_t inode = 0; inode < nodeEnergy_.size(); inode++)
        table->addValue(inode, jCol, nodeEnergy_[inode]);

      weights = 1.;

      return true;
    }

    if (name == "F_contact")
    {
      const IdxVector jtypes = table->addColumns(dofs_->getTypeNames()[SpecialCosseratRodModel::TRANS_PART]);
      IdxVector jdofs(jtypes.size());
      Vector disp;

      StateVector::get(disp, dofs_, globdat);
      Vector fcont(disp.size());
      fcont = 0.;
      computeContacts_(nullptr, fcont, disp);

      for (idx_t inode = 0; inode < allNodes_.size(); inode++)
      {
        dofs_->getDofIndices(jdofs, inode, jtypes);
        table->addRowValues(inode, jtypes, Vector(fcont[jdofs]));
      }

      weights = -1.;

      return true;
    }

    return false;
  }

  if (action == Actions::COMMIT)
  {
    // the last force evaluation was made at the committed state (see ExplicitModule::commit)
    Properties vars = Globdat::getVariables(globdat);
    double E_contact = 0.;
    double E_pot = 0.;

    vars.find(E_contact, "contactEnergy");
    vars.find(E_pot, "potentialEnergy");

    vars.set("contactEnergy", E_contact + energy_);
    vars.set("potentialEnergy", E_pot + energy_);

    return true;
  }

  return false;
}

//-----------------------------------------------------------------------
//   initPlate_
//-----------------------------------------------------------------------
void PlateContactModel::initPlate_

    (Plate &plate,
     const Properties &conf,
     const Properties &props,
     const IdxVector &isRodNode,
     const Properties &globdat) const
{
  const String context = getContext() + ", plate '" + plate.name + "'";
  Properties plateConf = conf;
  String dofName;
  double offset = 0.;

  props.get(dofName, DOF_PROP);
  props.get(plate.penalty, PENALTY_PROP);
  props.find(offset, OFFSET_PROP);
  plateConf.set(DOF_PROP, dofName);
  plateConf.set(PENALTY_PROP, plate.penalty);
  plateConf.set(OFFSET_PROP, offset);
  plate.warned = false;

  // the translational dofs are the first types, in the order of the space directions
  plate.axis = dofs_->findType(dofName);
  if (plate.axis < 0 || plate.axis >= allNodes_.rank())
    throw jem::IllegalInputException(context, "dof must be a displacement; list this model after the lattice");

  Matrix coords(allNodes_.rank(), allNodes_.size());
  allNodes_.getCoords(coords);
  const Vector x(coords(plate.axis, ALL));

  // the plate nodes, which must lie in a plane
  plate.group.ref(NodeGroup::get(plate.name, allNodes_, globdat, context).getIndices().clone());
  if (plate.group.size() == 0)
    throw jem::IllegalInputException(context, "the node group is empty");

  const double xMin = min(Vector(x[plate.group]));
  const double xMax = max(Vector(x[plate.group]));
  if (xMax - xMin > 1e-3 * radius_)
    throw jem::IllegalInputException(context, "the nodes do not lie in a plane");
  const double xPlate = 0.5 * (xMin + xMax);

  // all other rod nodes, and on which side of the plate they are
  IdxVector isChecked(isRodNode.clone());
  isChecked[plate.group] = 0;
  ArrayBuffer<idx_t> nodes;
  double distance = 0.;
  for (idx_t inode = 0; inode < allNodes_.size(); inode++)
    if (isChecked[inode])
    {
      nodes.pushBack(inode);
      distance += x[inode] - xPlate;
    }
  if (jem::isTiny(distance))
    throw jem::IllegalInputException(context, "the lattice is on neither side");

  plate.side = distance > 0. ? 1. : -1.;
  plate.surface = xPlate - plate.side * offset;
  plate.nodes.ref(nodes.toArray().clone());
  plate.nodeCoords.ref(Vector(x[plate.nodes]));

  jem::System::info(myName_) << myName_ << " : plate '" << plate.name << "' with " << plate.group.size()
                             << " nodes, surface at " << dofName << " = " << plate.surface << "\n";

  for (double xNode : plate.nodeCoords)
    if (plate.side * (xNode - plate.surface) < -1e-3 * radius_)
      throw jem::IllegalInputException(context, "rod nodes lie behind the surface; check its offset");

  // an overlap at the start is released at once
  idx_t overlaps = 0;
  for (double xNode : plate.nodeCoords)
    if (plate.side * (xNode - plate.surface) < (1. - 1e-3) * radius_)
      overlaps++;
  if (overlaps > 0)
    jem::System::warn() << myName_ << " : plate '" << plate.name << "' overlaps with " << overlaps
                        << " rod node(s) at the start and pushes them away; check its " << OFFSET_PROP << "\n";
}

//-----------------------------------------------------------------------
//   computeContacts_
//-----------------------------------------------------------------------
void PlateContactModel::computeContacts_

    (const Ref<MatrixBuilder> &mbld,
     const Vector &fint,
     const Vector &disp)
{
  if (!dofsValid_)
    updDofs_();

  energy_ = 0.;
  nodeEnergy_ = 0.;
  dofStiff_.resize(disp.size());
  dofStiff_ = 0.;

  for (Plate &plate : plates_)
  {
    const idx_t plateSize = plate.group.size();
    bool held = true;  // every plate dof is constrained
    bool fixed = true; // and none of them is linked to a dof that can move
    double surface = plate.surface;

    for (idx_t idof : plate.dofs)
    {
      surface += disp[idof] / plateSize;
      held = held && cons_->isSlaveDof(idof);
      fixed = fixed && cons_->isSlaveDof(idof) && cons_->masterDofCount(idof) == 0;
    }

    idx_t touching = 0;
    double plateForce = 0.; // on the plate, towards the side away from the lattice

    for (idx_t i = 0; i < plate.nodes.size(); i++)
    {
      const idx_t idof = plate.nodeDofs[i];
      const double penetration = radius_ - plate.side * (plate.nodeCoords[i] + disp[idof] - surface);

      if (penetration <= 0.)
        continue;

      const double force = plate.penalty * penetration;

      energy_ += 0.5 * force * penetration;
      nodeEnergy_[plate.nodes[i]] += 0.5 * force * penetration;
      // as for a pair of nodes, a plate that can move doubles the stiffness that the time step sees
      dofStiff_[idof] += (fixed ? 1. : 2.) * plate.penalty;
      fint[idof] -= plate.side * force;
      plateForce += plate.side * force;
      if (mbld)
      {
        mbld->addValue(idof, idof, plate.penalty);
        for (idx_t jdof : plate.dofs)
        {
          mbld->addValue(idof, jdof, -plate.penalty / plateSize);
          mbld->addValue(jdof, idof, -plate.penalty / plateSize);
        }
      }
      touching++;
    }

    if (touching == 0)
      continue;

    for (idx_t idof : plate.dofs)
      fint[idof] += plateForce / plateSize;

    if (!fixed)
      for (idx_t idof : plate.dofs)
      {
        dofStiff_[idof] += 2. * plate.penalty * touching / plateSize;
        if (mbld)
          for (idx_t jdof : plate.dofs)
            mbld->addValue(idof, jdof, plate.penalty * touching / (plateSize * plateSize));
      }

    if (!held && !plate.warned)
    {
      jem::System::warn() << myName_ << " : plate '" << plate.name << "' is not held along its normal: the contact pushes "
                          << "its nodes away, and they can move apart (reported once)\n";
      plate.warned = true;
    }
  }
}

//-----------------------------------------------------------------------
//   updDofs_
//-----------------------------------------------------------------------
void PlateContactModel::updDofs_()
{
  for (Plate &plate : plates_)
  {
    plate.dofs.resize(plate.group.size());
    dofs_->getDofIndices(plate.dofs, plate.group, plate.axis);
    plate.nodeDofs.resize(plate.nodes.size());
    dofs_->getDofIndices(plate.nodeDofs, plate.nodes, plate.axis);
  }

  dofsValid_ = true;
}

void PlateContactModel::invalidateDofs_()
{
  dofsValid_ = false;
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------
Ref<Model> PlateContactModel::makeNew

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat)
{
  return newInstance<PlateContactModel>(name, conf, props, globdat);
}

//-----------------------------------------------------------------------
//   declare
//-----------------------------------------------------------------------
void PlateContactModel::declare()
{
  using jive::model::ModelFactory;

  ModelFactory::declare(TYPE_NAME, &makeNew);
}
