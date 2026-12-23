/**
 * @file PlateContactModel.cpp
 * @author Til Gärtner
 * @brief Implementation of PlateContactModel class
 */

#include "models/PlateContactModel.h"
#include "models/SpecialCosseratRodModel.h"
#include "utils/SolverNames.h"
#include "utils/helpers.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/IllegalInputException.h>
#include <jem/base/System.h>
#include <jem/numeric/utilities.h>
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
const char *PlateContactModel::WIDTH_PROP = "width";
const char *PlateContactModel::TOUCHES_PROP = "touches";
const char *PlateContactModel::TIED_PROP = "tied";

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
  String groupName;
  double offset = 0.;

  plate.width = 0.;
  props.get(dofName, DOF_PROP);
  // rigid nodes (touches) have no radius, so they need a number
  plate.penalty = jive_helpers::getPenalty(props, PENALTY_PROP, props.contains(TOUCHES_PROP) ? 0. : radius_, true, globdat);
  props.find(offset, OFFSET_PROP);
  if (props.find(plate.width, WIDTH_PROP, 0., NAN))
    plateConf.set(WIDTH_PROP, plate.width);
  plateConf.set(DOF_PROP, dofName);
  plateConf.set(PENALTY_PROP, plate.penalty);
  plateConf.set(OFFSET_PROP, offset);
  plate.warned = false;

  // the translational dofs are the first types, in the order of the space directions
  const idx_t rank = allNodes_.rank();
  const idx_t axis = dofs_->findType(dofName);
  if (axis < 0 || axis >= rank)
    throw jem::IllegalInputException(context, "dof must be a displacement; list this model after the lattice");

  // the normal first; the other directions matter only at the edges
  plate.dirs.resize(plate.width > 0. ? rank : idx_t(1));
  for (idx_t i = 0; i < plate.dirs.size(); i++)
    plate.dirs[i] = (axis + i) % rank;

  Matrix coords(rank, allNodes_.size());
  allNodes_.getCoords(coords);
  const Vector x(coords(axis, ALL));

  // the plate nodes, which must lie in a plane
  plate.group.ref(NodeGroup::get(plate.name, allNodes_, globdat, context).getIndices().clone());
  if (plate.group.size() == 0)
    throw jem::IllegalInputException(context, "the node group is empty");

  const double xMin = min(Vector(x[plate.group]));
  const double xMax = max(Vector(x[plate.group]));
  if (xMax - xMin > 1e-3 * radius_)
    throw jem::IllegalInputException(context, "the nodes do not lie in a plane");
  const double xPlate = 0.5 * (xMin + xMax);

  // on which side of the plate the rods are
  IdxVector isChecked(isRodNode.clone());
  isChecked[plate.group] = 0;
  double distance = 0.;
  for (idx_t inode = 0; inode < allNodes_.size(); inode++)
    if (isChecked[inode])
      distance += x[inode] - xPlate;
  if (jem::isTiny(distance))
    throw jem::IllegalInputException(context, "the lattice is on neither side");
  plate.side = distance > 0. ? 1. : -1.;

  // the nodes to check: all other rod nodes, or those of a given group, which have no radius
  plate.radius = radius_;
  if (props.find(groupName, TOUCHES_PROP))
  {
    plateConf.set(TOUCHES_PROP, groupName);
    isChecked = 0;
    isChecked[NodeGroup::get(groupName, allNodes_, globdat, context).getIndices()] = 1;
    plate.radius = 0.;
  }
  if (props.find(groupName, TIED_PROP))
  {
    plateConf.set(TIED_PROP, groupName);
    isChecked[NodeGroup::get(groupName, allNodes_, globdat, context).getIndices()] = 0;
  }
  ArrayBuffer<idx_t> nodes;
  for (idx_t inode = 0; inode < allNodes_.size(); inode++)
    if (isChecked[inode])
      nodes.pushBack(inode);
  plate.nodes.ref(nodes.toArray().clone());

  // initial coordinates: middle of the surface and the nodes to check
  plate.center.resize(plate.dirs.size());
  plate.nodeCoords.resize(plate.dirs.size(), plate.nodes.size());
  plate.center[0] = xPlate - plate.side * offset;
  for (idx_t i = 0; i < plate.dirs.size(); i++)
  {
    const Vector xi(coords(plate.dirs[i], ALL));
    if (i > 0)
      plate.center[i] = sum(Vector(xi[plate.group])) / plate.group.size();
    plate.nodeCoords(i, ALL) = xi[plate.nodes];
  }

  jem::System::info(myName_) << myName_ << " : plate '" << plate.name << "' with " << plate.group.size()
                             << " nodes, surface at " << dofName << " = " << plate.center[0] << "\n";

  // an overlap at the start is released at once
  idx_t overlaps = 0;
  for (idx_t k = 0; k < plate.nodes.size(); k++)
  {
    bool beside = false;
    for (idx_t i = 1; i < plate.dirs.size(); i++)
      beside = beside || jem::numeric::abs(plate.nodeCoords(i, k) - plate.center[i]) > 0.5 * plate.width;
    if (beside)
      continue;

    const double height = plate.side * (plate.nodeCoords(0, k) - plate.center[0]);
    if (height < -1e-3 * radius_)
      throw jem::IllegalInputException(context, "rod nodes lie behind the surface; check its offset");
    if (height < plate.radius - 1e-3 * radius_)
      overlaps++;
  }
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

  // per direction, the normal first: position, force, stiffness and tangent of a plate, contact direction of a node
  double pos[3], plateForce[3], plateStiff[3], plateTang[3][3], n[3];
  bool fixed[3]; // no plate dof can move, not even through a link

  for (Plate &plate : plates_)
  {
    const idx_t dirCount = plate.dirs.size();
    const idx_t plateSize = plate.group.size();
    bool held = true; // every plate dof along the normal is constrained
    bool anyFree = false;

    for (idx_t i = 0; i < dirCount; i++)
    {
      pos[i] = plate.center[i];
      fixed[i] = true;
      plateForce[i] = plateStiff[i] = 0.;
      for (idx_t j = 0; j < dirCount; j++)
        plateTang[i][j] = 0.;

      for (idx_t p = 0; p < plateSize; p++)
      {
        const idx_t idof = plate.dofs(i, p);
        pos[i] += disp[idof] / plateSize;
        held = held && (i > 0 || cons_->isSlaveDof(idof));
        fixed[i] = fixed[i] && cons_->isSlaveDof(idof) && cons_->masterDofCount(idof) == 0;
      }
      anyFree = anyFree || !fixed[i];
    }

    bool touching = false;

    for (idx_t k = 0; k < plate.nodes.size(); k++)
    {
      const double height = plate.side * (plate.nodeCoords(0, k) + disp[plate.nodeDofs(0, k)] - pos[0]);
      double penetration = plate.radius - height;

      if (penetration <= 0.)
        continue;

      // beside the plate the closest point is on its edge: n from there to the node
      double beside = 0.;
      n[0] = plate.side;
      for (idx_t i = 1; i < dirCount; i++)
      {
        const double x = plate.nodeCoords(i, k) + disp[plate.nodeDofs(i, k)] - pos[i];
        n[i] = jem::numeric::sign(jem::max(0., jem::numeric::abs(x) - 0.5 * plate.width), x);
        beside += n[i] * n[i];
      }
      double turn = 0.; // penetration / distance, for the change of n in the tangent
      if (beside > 0.)
      {
        n[0] *= jem::max(0., height);
        const double distance = sqrt(n[0] * n[0] + beside);
        penetration = plate.radius - distance;
        if (penetration <= 0.)
          continue;
        turn = penetration / distance;
        for (idx_t i = 0; i < dirCount; i++)
          n[i] /= distance;
      }
      else // a node that came in from the side leaves there, not through the front
        for (idx_t i = 1; i < dirCount; i++)
        {
          const double x = plate.nodeCoords(i, k) + disp[plate.nodeDofs(i, k)] - pos[i];
          const double depth = 0.5 * plate.width - jem::numeric::abs(x);
          if (plate.radius + depth < penetration)
          {
            penetration = plate.radius + depth;
            for (idx_t j = 0; j < dirCount; j++)
              n[j] = 0.;
            n[i] = jem::numeric::sign(1., x);
          }
        }

      const double force = plate.penalty * penetration;
      double nSum = 0.;
      for (idx_t i = 0; i < dirCount; i++)
        nSum += jem::numeric::abs(n[i]);

      touching = true;
      energy_ += 0.5 * force * penetration;
      nodeEnergy_[plate.nodes[k]] += 0.5 * force * penetration;

      for (idx_t i = 0; i < dirCount; i++)
      {
        const idx_t idof = plate.nodeDofs(i, k);
        const double stiff = plate.penalty * jem::numeric::abs(n[i]) * nSum;

        // as for a pair of nodes, a plate that can move doubles the stiffness that the time step sees
        dofStiff_[idof] += (fixed[i] ? 1. : 2.) * stiff;
        plateStiff[i] += stiff;
        fint[idof] -= n[i] * force;
        plateForce[i] += n[i] * force;

        for (idx_t j = 0; mbld && j < dirCount; j++)
        {
          double tang = (1. + turn) * n[i] * n[j];
          if (i == j && jem::numeric::abs(n[i]) > 0.)
            tang -= turn;
          tang *= plate.penalty;
          plateTang[i][j] += tang;

          mbld->addValue(idof, plate.nodeDofs(j, k), tang);
          for (idx_t p = 0; p < plateSize; p++)
          {
            mbld->addValue(idof, plate.dofs(j, p), -tang / plateSize);
            mbld->addValue(plate.dofs(i, p), plate.nodeDofs(j, k), -tang / plateSize);
          }
        }
      }
    }

    if (!touching)
      continue;

    for (idx_t i = 0; i < dirCount; i++)
      for (idx_t p = 0; p < plateSize; p++)
      {
        const idx_t idof = plate.dofs(i, p);
        fint[idof] += plateForce[i] / plateSize;
        if (!fixed[i])
          dofStiff_[idof] += 2. * plateStiff[i] / plateSize;

        for (idx_t j = 0; mbld && anyFree && j < dirCount; j++)
          for (idx_t q = 0; q < plateSize; q++)
            mbld->addValue(idof, plate.dofs(j, q), plateTang[i][j] / (plateSize * plateSize));
      }

    // a single node is a body of its own, as those of ImpactBC
    if (!held && plateSize > 1 && !plate.warned)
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
    // the first dof types are the displacements, in the order of the space directions
    plate.dofs.resize(plate.dirs.size(), plate.group.size());
    plate.nodeDofs.resize(plate.dirs.size(), plate.nodes.size());
    for (idx_t i = 0; i < plate.dirs.size(); i++)
    {
      for (idx_t p = 0; p < plate.group.size(); p++)
        plate.dofs(i, p) = dofs_->getDofIndex(plate.group[p], plate.dirs[i]);
      for (idx_t k = 0; k < plate.nodes.size(); k++)
        plate.nodeDofs(i, k) = dofs_->getDofIndex(plate.nodes[k], plate.dirs[i]);
    }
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
