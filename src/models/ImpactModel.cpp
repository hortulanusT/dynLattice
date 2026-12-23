/**
 * @file ImpactModel.cpp
 * @author Til Gärtner
 * @brief Implementation of impact model
 */

#include "models/ImpactModel.h"
#include "models/PlateContactModel.h"
#include "utils/helpers.h"

#include <jem/base/ClassTemplate.h>
#include <jem/base/IllegalInputException.h>
#include <jive/algebra/MatrixBuilder.h>
#include <jive/model/StateVector.h>

using jem::ALL;
using jive::Matrix;
using jive::fem::XNodeSet;
using jive::model::ActionParams;
using jive::model::StateVector;

JEM_DEFINE_CLASS(ImpactModel);

//=======================================================================
//   class ImpactModel
//=======================================================================

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------

const char *ImpactModel::TYPE_NAME = "ImpactBC";
const char *ImpactModel::NODES_PROP = "nodeGroups";
const char *ImpactModel::DOF_PROP = "dofs";
const char *ImpactModel::WEIGHTS_PROP = "weights";
const char *ImpactModel::BODIES_PROP = "bodies";
const char *ImpactModel::BODY_DOF_PROP = "dof";
const char *ImpactModel::MASS_PROP = "mass";
const char *ImpactModel::VELOCITY_PROP = "velocity";
const char *ImpactModel::POSITION_PROP = "position";

//-----------------------------------------------------------------------
//   constructors & destructor
//-----------------------------------------------------------------------

ImpactModel::ImpactModel

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat) :

                                  Super(name)

{
  // Get the Properties associated with this model
  Properties myProps = props.findProps(myName_);
  Properties myConf = conf.makeProps(myName_);

  nodes_ = NodeSet::get(globdat, getContext());
  dofs_ = DofSpace::get(globdat, getContext());
  cons_ = Constraints::get(dofs_, globdat);

  if (myProps.contains(BODIES_PROP))
  {
    initBodies_(myConf, myProps, globdat);
    return;
  }

  jem::System::warn() << myName_ << " : the input with '" << WEIGHTS_PROP
                      << "' is deprecated and may be removed; use '" << BODIES_PROP << "'\n";

  // get the node Groups
  myProps.get(nodeGroups_, NODES_PROP);
  myConf.set(NODES_PROP, nodeGroups_);
  // get the dofs
  myProps.get(dofNames_, DOF_PROP);
  myConf.set(DOF_PROP, dofNames_);
  // get the weights
  myProps.get(weights_, WEIGHTS_PROP);
  myConf.set(WEIGHTS_PROP, weights_);

  JEM_PRECHECK2(nodeGroups_.size() == dofNames_.size(), "NodeGroups and Dofs need to have the same length! ");
  JEM_PRECHECK2(nodeGroups_.size() == weights_.size(), "NodeGroups and Weights need to have the same length! ");
}

//-----------------------------------------------------------------------
//   takeAction
//-----------------------------------------------------------------------

bool ImpactModel::takeAction

    (const String &action,
     const Properties &params,
     const Properties &globdat)

{
  bool actionTaken = false;

  if (contact_)
    actionTaken = contact_->takeAction(action, params, globdat);

  if (bodies_.size() == 0)
  {
    if (action == Actions::GET_CONSTRAINTS)
      applyWeights_(globdat);

    return false;
  }

  if (action == Actions::INIT || action == Actions::GET_CONSTRAINTS)
  {
    holdBodies_();
    actionTaken = true;
  }

  if (action == Actions::INIT)
  {
    Vector velo;
    StateVector::get(velo, jive::model::STATE1, dofs_, globdat);

    for (const Body &body : bodies_)
    {
      velo[dofs_->getDofIndex(body.inode, axis_)] = body.velocity;
      for (idx_t inode : body.tied)
        velo[dofs_->getDofIndex(inode, axis_)] = body.velocity;
    }
  }

  if (action == Actions::GET_MATRIX2)
  {
    Ref<jive::algebra::MatrixBuilder> mbld;
    params.get(mbld, ActionParams::MATRIX2);

    // the same mass in every direction, as for any node; the body only moves along one
    for (const Body &body : bodies_)
      for (idx_t itype = 0; itype < nodes_.rank(); itype++)
      {
        const idx_t idof = dofs_->getDofIndex(body.inode, itype);
        mbld->addValue(idof, idof, body.mass);
      }
    actionTaken = true;
  }

  return actionTaken;
}

//-----------------------------------------------------------------------
//   initBodies_
//-----------------------------------------------------------------------

void ImpactModel::initBodies_

    (const Properties &conf,
     const Properties &props,
     const Properties &globdat)

{
  StringVector names;
  String dofName;

  Properties myConf = conf;
  XNodeSet nodes = XNodeSet::get(globdat, getContext());
  Ref<XDofSpace> dofs = XDofSpace::get(nodes.getData(), globdat);

  props.get(names, BODIES_PROP);
  myConf.set(BODIES_PROP, names);
  props.get(dofName, BODY_DOF_PROP);
  myConf.set(BODY_DOF_PROP, dofName);

  axis_ = dofs_->findType(dofName);
  if (axis_ < 0 || axis_ >= nodes.rank())
    throw jem::IllegalInputException(getContext(), "dof must be a displacement; list this model after the lattice");

  // the contact model gets the properties of the bodies as those of its plates
  Properties contactProps = props.makeProps("contact");
  StringVector plates(names.size());
  idx_t plateCount = 0;

  bodies_.resize(names.size());
  for (idx_t i = 0; i < names.size(); i++)
  {
    Body &body = bodies_[i];
    const String context = getContext() + ", body '" + names[i] + "'";
    Properties bodyProps = props.getProps(names[i]);
    Properties bodyConf = myConf.makeProps(names[i]);
    Assignable<NodeGroup> group = jive::fem::newNodeGroup(ALL, nodes);
    String groupName;
    bool placed = false; // whether other nodes tell where the body is

    body.name = names[i];
    body.velocity = 0.;
    bodyProps.get(body.mass, MASS_PROP);
    bodyProps.find(body.velocity, VELOCITY_PROP);
    bodyConf.set(MASS_PROP, body.mass);
    bodyConf.set(VELOCITY_PROP, body.velocity);
    if (body.mass <= 0.)
      throw jem::IllegalInputException(context, "the mass must be positive");
    if (NodeGroup::find(body.name, nodes, globdat))
      throw jem::IllegalInputException(context, "there is already a node group with this name");

    // the node: in the middle of the nodes that are tied to the body or touched by it, else of all nodes
    if (bodyProps.find(groupName, PlateContactModel::TOUCHES_PROP))
    {
      group = NodeGroup::get(groupName, nodes, globdat, context);
      placed = true;
    }
    if (bodyProps.find(groupName, PlateContactModel::TIED_PROP))
    {
      group = NodeGroup::get(groupName, nodes, globdat, context);
      body.tied.ref(group.getIndices().clone());
      bodyConf.set(PlateContactModel::TIED_PROP, groupName);
      placed = true;
    }

    Matrix coords(nodes.rank(), group.size());
    Vector position(nodes.rank());
    group.getCoords(coords);
    for (idx_t j = 0; j < nodes.rank(); j++)
      position[j] = sum(Vector(coords(j, ALL))) / group.size();
    if (!bodyProps.find(position[axis_], POSITION_PROP) && !placed)
      throw jem::IllegalInputException(context, "position is missing");
    bodyConf.set(POSITION_PROP, position[axis_]);

    body.inode = nodes.addNode(position);
    for (idx_t itype = 0; itype < dofs->typeCount(); itype++)
      dofs->addDof(body.inode, itype);
    IdxVector inodes(1);
    inodes = body.inode;
    jive::fem::newNodeGroup(inodes, nodes).store(body.name, globdat);

    if (bodyProps.contains(PlateContactModel::PENALTY_PROP))
    {
      bodyProps.set(PlateContactModel::DOF_PROP, dofName);
      contactProps.set(body.name, bodyProps);
      plates[plateCount++] = body.name;
    }

    jem::System::info(myName_) << myName_ << " : body '" << body.name << "' of mass " << body.mass << " at " << dofName
                               << " = " << position[axis_] << ", velocity " << body.velocity << ", "
                               << body.tied.size() << " nodes tied to it\n";
  }

  if (plateCount == 0)
    return;

  contactProps.set("type", PlateContactModel::TYPE_NAME);
  contactProps.set(PlateContactModel::PLATES_PROP, StringVector(plates[jem::SliceTo(plateCount)]));
  double radius;
  props.get(radius, PlateContactModel::RADIUS_PROP);
  contactProps.set(PlateContactModel::RADIUS_PROP, radius);
  if (props.find(dofName, PlateContactModel::RODS_PROP))
    contactProps.set(PlateContactModel::RODS_PROP, dofName);

  contact_ = jive::model::ModelFactory::newInstance("contact", conf, props, globdat);
}

//-----------------------------------------------------------------------
//   holdBodies_
//-----------------------------------------------------------------------

void ImpactModel::holdBodies_() const
{
  // called on every GET_CONSTRAINTS: only changes are written
  for (const Body &body : bodies_)
    for (idx_t itype = 0; itype < dofs_->typeCount(); itype++)
    {
      const idx_t bodyDof = dofs_->getDofIndex(body.inode, itype);

      if (itype != axis_)
        jive_helpers::setDofValue(*cons_, bodyDof, 0.);
      for (idx_t inode : body.tied)
        if (itype == axis_)
          jive_helpers::linkDofs(*cons_, dofs_->getDofIndex(inode, itype), bodyDof, 1.);
        else
          jive_helpers::setDofValue(*cons_, dofs_->getDofIndex(inode, itype), 0.);
    }

  cons_->compress();
}

//-----------------------------------------------------------------------
//   applyWeights_
//-----------------------------------------------------------------------

void ImpactModel::applyWeights_

    (const Properties &globdat) const

{
  double force;

  Assignable<NodeGroup> group;
  IdxVector inodes;

  idx_t itype;
  IdxVector idofs;

  for (idx_t i = 0; i < nodeGroups_.size(); i++)
  {
    if (Globdat::hasVariable(nodeGroups_[i], globdat))
    {
      Globdat::getVariables(nodeGroups_[i], globdat).getProps("resp").get(force, dofNames_[i]);

      group = NodeGroup::get(nodeGroups_[i], nodes_, globdat, getContext());
      inodes.resize(group.size());
      inodes = group.getIndices();

      itype = dofs_->findType(dofNames_[i]);
      idofs.resize(group.size());
      dofs_->getDofIndices(idofs, inodes, itype);

      jem::System::info() << " ...Applying acceleration of " << -1. * force / weights_[i] << " to " << nodeGroups_[i] << jem::io::endl;

      // re-applied on every GET_CONSTRAINTS: update the values only
      for (idx_t idof : idofs)
        jive_helpers::setDofValue(*cons_, idof, -1. * force / weights_[i]);
    }
    else
      jem::System::warn() << "No Force data for " << nodeGroups_[i] << " in global Database!\n";
  }
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------

Ref<Model> ImpactModel::makeNew

    (const String &name,
     const Properties &conf,
     const Properties &props,
     const Properties &globdat)

{
  return newInstance<Self>(name, conf, props, globdat);
}

//-----------------------------------------------------------------------
//   declare
//-----------------------------------------------------------------------

void ImpactModel::declare()
{
  using jive::model::ModelFactory;

  ModelFactory::declare(TYPE_NAME, &makeNew);
  ModelFactory::declare(CLASS_NAME, &makeNew);
}
