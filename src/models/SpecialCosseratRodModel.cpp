/**
 * @file SpecialCosseratRodModel.cpp
 * @author Til Gärtner
 * @brief Implementation of SpecialCosseratRodModel class
 *
 * Implementation of the special Cosserat rod finite element model with
 * geometrically exact kinematics.
 */

#include "models/SpecialCosseratRodModel.h"
#include "utils/SolverNames.h"

#include <jem/base/ClassTemplate.h>
#include <limits>
#include <math.h>

#include <jive/algebra/SparseMatrixObject.h>
using jem::newInstance;
using jem::SliceTo;
using jive_helpers::expTangent;
using jive_helpers::mul3;

//=======================================================================
//   class SpecialCosseratRodModel
//=======================================================================

JEM_DEFINE_CLASS(SpecialCosseratRodModel);

//-----------------------------------------------------------------------
//   static data
//-----------------------------------------------------------------------

const char *SpecialCosseratRodModel::TYPE_NAME = "specialCosseratRod";
const char *SpecialCosseratRodModel::TRANS_DOF_DEFAULT = "trans_";
const char *SpecialCosseratRodModel::ROT_DOF_DEFAULT = "rot_";
const char *SpecialCosseratRodModel::TRANS_DOF_NAMES = "dofNamesTrans";
const char *SpecialCosseratRodModel::ROT_DOF_NAMES = "dofNamesRot";
const char *SpecialCosseratRodModel::SYMMETRIC_ONLY = "symmetric_tanget_stiffness";
const char *SpecialCosseratRodModel::MATERIAL_Y_DIR = "material_ey";
const char *SpecialCosseratRodModel::GIVEN_NODES = "given_dir_nodes";
const char *SpecialCosseratRodModel::GIVEN_DIRS = "given_dir_dirs";
const char *SpecialCosseratRodModel::HINGES = "hinges";
const idx_t SpecialCosseratRodModel::TRANS_DOF_COUNT = 3;
const idx_t SpecialCosseratRodModel::ROT_DOF_COUNT = 3;
const double SpecialCosseratRodModel::TWIST_LIMIT = 170.;
const double SpecialCosseratRodModel::Y_DIR_TOLERANCE = 0.02;
const Slice SpecialCosseratRodModel::TRANS_PART = jem::SliceFromTo(0, TRANS_DOF_COUNT);
const Slice SpecialCosseratRodModel::ROT_PART = jem::SliceFromTo(TRANS_DOF_COUNT, TRANS_DOF_COUNT + ROT_DOF_COUNT);

//-----------------------------------------------------------------------
//   constructor
//-----------------------------------------------------------------------

SpecialCosseratRodModel::SpecialCosseratRodModel

    (const String &name, const Properties &conf, const Properties &props,
     const Properties &globdat)
    :

      Model(name)

{
  // Get the Properties associated with this model
  Properties myProps = props.findProps(myName_);
  Properties myConf = conf.makeProps(myName_);

  // Get the element name from the global database
  String elementsName = jem::util::StringUtils::split(myName_, '.').back();

  // ARRANGE DOF NAMES FIRST
  // set the default
  Array<String> trans_dofs(TRANS_DOF_COUNT);
  Array<String> rot_dofs(ROT_DOF_COUNT);

  for (idx_t i = 0; i < TRANS_DOF_COUNT; i++)
    trans_dofs[i] = TRANS_DOF_DEFAULT + String(i);
  for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
    rot_dofs[i] = ROT_DOF_DEFAULT + String(i);

  // get the names
  myProps.find(trans_dofs, TRANS_DOF_NAMES);
  myProps.find(rot_dofs, ROT_DOF_NAMES);

  myConf.set(TRANS_DOF_NAMES, trans_dofs);
  myConf.set(ROT_DOF_NAMES, rot_dofs);

  // create hinges in the first step (if neccessary)
  if (myProps.contains(HINGES))
  {
    Properties hingeProps = myProps.getProps(HINGES);
    hingeProps.set("material", material_);
    hingeProps.set("elements", jive::util::joinNames(elementsName, HINGES));
    hinges_ = jive::model::ModelFactory::newInstance(HINGES, myConf, myProps, globdat);
  }
  else
    hinges_ = nullptr;

  // Get the elements and nodes from the global database
  allElems_ = ElementSet::get(globdat, getContext()); // all the elements
  rodElems_ = ElementGroup::get(myName_, allElems_, globdat,
                                getContext()); // only the desired group
  allNodes_ = allElems_.getNodes();            // all the inodes

  // the nodes of this rod
  rodNodeIdx_.ref(rodElems_.getNodeIndices());

  // Initialize the internal shape.
  myProps.makeProps("stiffShape").set("numPoints", allElems_.getElemNodeCount(rodElems_.getIndex(0)));
  shapeK_ = newInstance<Line3D>("stiffShape", myConf, myProps);
  myProps.makeProps("massShape").set("numPoints", allElems_.getElemNodeCount(rodElems_.getIndex(0)));
  myProps.makeProps("massShape").set("intScheme", "Gauss" + String(allElems_.getElemNodeCount(rodElems_.getIndex(0))));
  shapeM_ = newInstance<Line3D>("massShape", myConf, myProps);

  // Check whether the mesh is valid.
  rodElems_.checkElements(getContext(), shapeK_->nodeCount());
  rodElems_.checkElements(getContext(), shapeM_->nodeCount());
  initElemNodes_();

  // Define the DOFs.
  Ref<XDofSpace> dofs = XDofSpace::get(allNodes_.getData(), globdat);
  transTypes_.resize(TRANS_DOF_COUNT);
  rotTypes_.resize(ROT_DOF_COUNT);
  jtypes_.resize(TRANS_DOF_COUNT + ROT_DOF_COUNT);

  // create the DOFs
  for (idx_t i = 0; i < TRANS_DOF_COUNT; i++)
    transTypes_[i] = dofs->addType(trans_dofs[i]);
  for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
    rotTypes_[i] = dofs->addType(rot_dofs[i]);

  jtypes_[TRANS_PART] = transTypes_;
  jtypes_[ROT_PART] = rotTypes_;

  // Assign the DOFs to the inodes (all of them, not only those of this rod: the numbering must stay as it was;
  // usually the first rod does it, the others find nothing missing)
  if (dofs->dofCount() < allNodes_.size() * dofs->typeCount())
    for (idx_t inode = 0; inode < allNodes_.size(); inode++)
    {
      for (idx_t idof = 0; idof < transTypes_.size(); idof++)
        dofs->addDof(inode, transTypes_[idof]);
      for (idx_t idof = 0; idof < rotTypes_.size(); idof++)
        dofs->addDof(inode, rotTypes_[idof]);
    }

  // get the nonmutable DOF-Space into the class member
  dofs_ = dofs;

  // the cached node dofs depend on the numbering of the DofSpace
  nodeDofsValid_ = false;
  jem::util::connect(dofs_->newSizeEvent, this, &SpecialCosseratRodModel::invalidateNodeDofs_);
  jem::util::connect(dofs_->newOrderEvent, this, &SpecialCosseratRodModel::invalidateNodeDofs_);

  // get the material
  props.set(joinNames(myName_, "material.ipCount"), shapeK_->ipointCount());
  props.set(joinNames(myName_, "material.elemCount"), rodElems_.size());
  material_ = MaterialFactory::newInstance(joinNames(myName_, "material"), conf, props, globdat);

  // get the incremental property
  staticRun_ = false;
  symOnly_ = false;
  myProps.find(symOnly_, SYMMETRIC_ONLY);
  myConf.set(SYMMETRIC_ONLY, symOnly_);

  // Get the material parameters.
  if (myProps.find(materialYDir_, MATERIAL_Y_DIR))
  {
    if (materialYDir_.size() != TRANS_DOF_COUNT || !(jem::numeric::abs(norm2(materialYDir_) - 1.) <= Y_DIR_TOLERANCE))
      throw jem::IllegalInputException(getContext(), String(MATERIAL_Y_DIR) + " must be a unit vector with three components");
    myConf.set(MATERIAL_Y_DIR, materialYDir_);
  }

  // get given node dirs
  if (myProps.find(givenNodes_, GIVEN_NODES))
  {
    Vector givenDirs(givenNodes_.size() * TRANS_DOF_COUNT);
    givenDirs_.resize(TRANS_DOF_COUNT, givenNodes_.size());

    myProps.get(givenDirs, GIVEN_DIRS);
    myConf.set(GIVEN_NODES, givenNodes_);
    myConf.set(GIVEN_DIRS, givenDirs);

    vec2mat(givenDirs_.transpose(), givenDirs);
  }
  else if (Globdat::hasVariable(joinNames("tangents", elementsName),
                                globdat))
  {
    Properties tangentVars = Globdat::getVariables(
        joinNames("tangents", elementsName), globdat);
    tangentVars.get(givenNodes_, GIVEN_NODES);

    Vector givenDirs(givenNodes_.size() * TRANS_DOF_COUNT);
    givenDirs_.resize(TRANS_DOF_COUNT, givenNodes_.size());

    tangentVars.get(givenDirs, GIVEN_DIRS);
    myConf.set(GIVEN_NODES, givenNodes_);
    myConf.set(GIVEN_DIRS, givenDirs);

    vec2mat(givenDirs_.transpose(), givenDirs);
  }
}

//-----------------------------------------------------------------------
//   takeAction
//-----------------------------------------------------------------------

// Performs an action requested by a module or a parent model.

bool SpecialCosseratRodModel::takeAction

    (const String &action, const Properties &params,
     const Properties &globdat)

{
  using jive::model::ActionParams;
  using jive::model::Actions;
  using jive::model::StateVector;

  // REPORT(action)
  // TEST_CONTEXT(myName_)
  // TEST_CONTEXT(params)

  if (action == SolverNames::GET_ROT_DOFS)
  {
    // the rotation dofs of this rod are rotation vectors: tell the explicit integrators (dofs_SO3)
    Array<String> names(ROT_DOF_COUNT);
    Array<String> known;
    for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
      names[i] = dofs_->getTypeName(rotTypes_[i]);
    if (params.find(known, SolverNames::ROT_DOFS) && !jem::equal(known, names))
      throw jem::IllegalInputException(getContext(), "rods with different rotation dof names");
    params.set(SolverNames::ROT_DOFS, names);
    return true;
  }

  if (action == SolverNames::GET_MAX_FREQUENCY)
  {
    double omega = 0.; // highest frequency of the rods asked before
    bool lumped = false;
    params.find(omega, SolverNames::MAX_FREQUENCY);
    globdat.find(lumped, SolverNames::LUMPED_MASS);

    omega = jem::max(omega, getMaxFrequency_(lumped));

    params.set(SolverNames::MAX_FREQUENCY, omega);
    return true;
  }

  if (action == Actions::INIT)
  {
    initRotation_();
    initShape_();
    initMass_();
    initStrain_();
    // TEST_CONTEXT(LambdaN_)
    // TEST_CONTEXT(matStrain0_)
    // if (hinges_)
    //   hinges_->takeAction(action, params, globdat);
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

    // Check whether the requested table is supported by
    // this model.
    if (table->getRowItems() == allElems_.getData())
    {
      Vector disp;
      StateVector::get(disp, dofs_, globdat);

      if (name == "strain")
        getStrainTable_(*table, weights, disp);
      else if (name == "stress")
        getStressTable_(*table, weights, disp);
      else if (name == "mat_strain")
        getStrainTable_(*table, weights, disp, true);
      else if (name == "mat_stress")
        getStressTable_(*table, weights, disp, true);
      else
        getMaterialTable_(*table, weights, name);

      return true;
    }

    if (table->getRowItems() == allNodes_.getData())
    {
      Vector disp;
      StateVector::get(disp, dofs_, globdat);

      if (name == "potentialEnergy" || name == "strainEnergy")
        getPotentialEnergy_(*table, weights, disp, name);
      if (name == "dissipatedEnergy")
        getDissipatedEnergy_(*table, weights, disp);
    }
  }

  if (action == Actions::GET_MATRIX0)
  {
    staticRun_ = true;
    Ref<MatrixBuilder> mbld;
    Vector fint;
    Vector disp;
    String loadCase = "";

    // Get the action-specific parameters.
    params.get(mbld, ActionParams::MATRIX0);
    params.get(fint, ActionParams::INT_VECTOR);
    // TEST_CONTEXT ( fint )

    // get the load case
    globdat.find(loadCase, jive::app::PropNames::LOAD_CASE);

    // Get the current displacements.
    StateVector::get(disp, dofs_, globdat);
    // TEST_CONTEXT( disp )

    // Assemble the global stiffness matrix together with
    // the internal vector.
    assemble_(*mbld, fint, disp, loadCase);

    // // DEBUGGING
    // IdxVector dofList(fint.size());
    // Matrix K(fint.size(), fint.size());
    // Matrix D(dofs_->typeCount(), allNodes_.size());
    // Matrix F(dofs_->typeCount(), allNodes_.size());
    // for (idx_t i = 0; i < dofList.size(); i++)
    //   dofList[i] = i;
    // mbld->getBlock(K, dofList, dofList);
    // vec2mat(D.transpose(), disp);
    // vec2mat(F.transpose(), fint);
    // REPORT(action)
    // TEST_CONTEXT(D)
    // TEST_CONTEXT(K)
    // TEST_CONTEXT(F)

    // if (hinges_)
    //   hinges_->takeAction(action, params, globdat);
    return true;
  }

  if (action == Actions::GET_MATRIX2)
  {
    Ref<MatrixBuilder> mbld;
    Vector disp;

    bool lumped = false;

    params.get(mbld, ActionParams::MATRIX2);
    StateVector::get(disp, dofs_, globdat);
    globdat.find(lumped, SolverNames::LUMPED_MASS);

    assembleM_(*mbld, disp, lumped);

    // // DEBUGGING
    // IdxVector dofList(dofs_->dofCount());
    // Matrix M(dofList.size(), dofList.size());
    // for (idx_t i = 0; i < dofList.size(); i++)
    //   dofList[i] = i;
    // mbld->getBlock(M, dofList, dofList);
    // REPORT(action)
    // TEST_CONTEXT(mbld->toString())
    // TEST_CONTEXT(M)

    return true;
  }

  // Only the gyroscopic part of GET_INT_VECTOR, added onto INT_VECTOR. It lets the
  // explicit integrators reuse an internal force evaluated without MATRIX2.
  if (action == "GET_GYRO_VECTOR")
  {
    Vector fint;
    Vector velo;
    Ref<AbstractMatrix> mass;

    if (!params.find(mass, ActionParams::MATRIX2))
      return false;
    params.get(fint, ActionParams::INT_VECTOR);
    StateVector::get(velo, jive::model::STATE1, dofs_, globdat);
    assembleGyro_(fint, velo, mass);

    return true;
  }

  if (action == Actions::GET_INT_VECTOR)
  {
    Vector fint;
    Vector disp;
    Vector velo;
    Ref<AbstractMatrix> mass;
    String loadCase = "";

    // Get the action-specific parameters.
    params.get(fint, ActionParams::INT_VECTOR);

    // get the load case
    globdat.find(loadCase, jive::app::PropNames::LOAD_CASE);

    // Get the current displacements, and the velocities for the damping (none in static runs).
    StateVector::get(disp, dofs_, globdat);
    StateVector::find(velo, jive::model::STATE1, dofs_, globdat);

    // Assemble the global stiffness matrix together with
    // the internal vector.
    assemble_(fint, disp, loadCase, velo);

    if (params.find(mass, ActionParams::MATRIX2))
    {
      if (velo.size() == 0) // not found above: report it
        StateVector::get(velo, jive::model::STATE1, dofs_, globdat);
      assembleGyro_(fint, velo, mass);
    }

    // //DEBUGGING
    // Matrix      F ( dofs_->typeCount(), nodes_.size() );
    // vec2mat( F.transpose(), fint );
    // TEST_CONTEXT ( F )

    // if (hinges_)
    //   hinges_->takeAction(action, params, globdat);
    return true;
  }

  if (action == Actions::ADVANCE)
  {
    if (staticRun_)
      updateRotShift_(globdat);
    return true;
  }

  if (action == Actions::COMMIT)
  {
    checkTwist_(globdat);
    material_->applyDeform();
#ifndef NDEBUG
    energiesStored_ = true;
#endif

    Properties vars = Globdat::getVariables(globdat);
    double E_pot = 0.;
    double E_strain = 0.;
    double E_diss = 0.;

    vars.find(E_pot, "potentialEnergy");
    vars.find(E_strain, "strainEnergy");
    vars.find(E_diss, "dissipatedEnergy");

    double dE_pot = 0.;
    double dE_diss = 0.;
    double viscPower = 0.;
    getEnergies_(dE_pot, dE_diss, viscPower);
#ifndef NDEBUG
    energiesStored_ = false;
#endif
    E_diss += dE_diss;
    E_pot += dE_pot;
    E_strain += dE_pot;

    // the contact models add their part to potentialEnergy (and contactEnergy) at their COMMIT
    vars.set("potentialEnergy", E_pot);
    vars.set("strainEnergy", E_strain);
    vars.set("dissipatedEnergy", E_diss);

    double E_visc = 0.;
    vars.find(E_visc, "viscousEnergy");
    // written so that a NaN is not skipped and reaches the output
    if (!(jem::numeric::abs(viscPower_) <= 0. && jem::numeric::abs(viscPower) <= 0.))
      viscEnergy_ += jive_helpers::getStepEnergy(viscPower_, viscPower, globdat);
    viscPower_ = viscPower;
    vars.set("viscousEnergy", E_visc + viscEnergy_);

    return true;
  }

  if (action == Actions::SHUTDOWN)
  {
    if (twistedCount_ > 0)
      jem::System::warn() << myName_ << " : the nodes of " << twistedCount_ << " element(s) were twisted by more than "
                          << TWIST_LIMIT << " degrees, first at t = " << twistTime_
                          << ". Do not trust the results after that without checking the energy\n";
    return true;
  }

  if (action == Actions::CANCEL)
  {
    material_->rejectDeform();
    return true;
  }

  // if (hinges_)
  //   return hinges_->takeAction(action, params, globdat);
  // else
  return false;
}
//-----------------------------------------------------------------------
//   getMaterialTable_ (plastic version)
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::getMaterialTable_

    (XTable &mat_table, const Vector &weights, const String &name)
{
  IdxVector icols(dofs_->typeCount());
  String dofName;

  // add all the dofs to the Table
  for (idx_t idof = 0; idof < dofs_->typeCount(); idof++)
  {
    dofName = dofs_->getTypeName(idof);
    if (idof < TRANS_DOF_COUNT)
      icols[idof] = mat_table.addColumn(
          "gamma_" + dofName[SliceFrom(dofName.size() - 1)]);
    else
      icols[idof] = mat_table.addColumn(
          "kappa_" + dofName[SliceFrom(dofName.size() - 1)]);
  }

  material_->getTable(mat_table, weights, name, rodElems_.getIndices());
}
//-----------------------------------------------------------------------
//   getStrainTable_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::getStrainTable_

    (XTable &strain_table, const Vector &weights, const Vector &disp,
     const bool mat_vals)
{
  const idx_t elemCount = rodElems_.size();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  String dofName = "";

  IdxVector icols(dofs_->typeCount());
  IdxVector inodes;

  Vector ipWeights(ipCount);
  Matrix Lambda_r(TRANS_DOF_COUNT, TRANS_DOF_COUNT);
  Matrix nodePhi_0(TRANS_DOF_COUNT, nodeCount);
  Matrix nodeU(TRANS_DOF_COUNT, nodeCount);
  Cubix nodeLambda(TRANS_DOF_COUNT, TRANS_DOF_COUNT, nodeCount);

  Matrix strain(TRANS_DOF_COUNT + ROT_DOF_COUNT, ipCount);

  // add all the dofs to the Table
  for (idx_t idof = 0; idof < dofs_->typeCount(); idof++)
  {
    dofName = dofs_->getTypeName(idof);
    if (idof < TRANS_DOF_COUNT)
      icols[idof] = strain_table.addColumn(
          "gamma_" + dofName[SliceFrom(dofName.size() - 1)]);
    else
      icols[idof] = strain_table.addColumn(
          "kappa_" + dofName[SliceFrom(dofName.size() - 1)]);
  }

  // iterate through the elements
  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    idx_t ielem = rodElems_.getIndices()[ie];
    inodes.ref(elemNodes_[ie]);
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    getStrains_(strain, ipWeights, nodePhi_0, nodeU, nodeLambda, ie,
                !mat_vals);

    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      strain_table.addRowValues(ielem, icols, strain(ALL, ip));
      weights[ielem] += 1.;
    }
  }
}

//-----------------------------------------------------------------------
//   getStressTable_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::getStressTable_

    (XTable &stress_table, const Vector &weights, const Vector &disp,
     const bool mat_vals)
{
  const idx_t elemCount = rodElems_.size();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  String dofName = "";

  IdxVector icols(dofs_->typeCount());
  IdxVector inodes;

  Vector ipWeights(ipCount);
  Matrix Lambda_r(TRANS_DOF_COUNT, TRANS_DOF_COUNT);
  Matrix nodePhi_0(TRANS_DOF_COUNT, nodeCount);
  Matrix nodeU(TRANS_DOF_COUNT, nodeCount);
  Cubix nodeLambda(TRANS_DOF_COUNT, TRANS_DOF_COUNT, nodeCount);

  Matrix stress(TRANS_DOF_COUNT + ROT_DOF_COUNT, ipCount);

  // add all the dofs to the Table
  for (idx_t idof = 0; idof < dofs_->typeCount(); idof++)
  {
    dofName = dofs_->getTypeName(idof);
    if (idof < TRANS_DOF_COUNT)
      icols[idof] = stress_table.addColumn(
          "n_" + dofName[SliceFrom(dofName.size() - 1)]);
    else
      icols[idof] = stress_table.addColumn(
          "m_" + dofName[SliceFrom(dofName.size() - 1)]);
  }

  // iterate through the elements
  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    idx_t ielem = rodElems_.getIndex(ie);
    inodes.ref(elemNodes_[ie]);
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    getStresses_(stress, ipWeights, nodePhi_0, nodeU, nodeLambda, ie,
                 !mat_vals);

    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      stress_table.addRowValues(ielem, icols, stress(ALL, ip));
      weights[ielem] += 1.;
    }
  }
}

//-----------------------------------------------------------------------
//  initShape_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::initShape_()
{
  const idx_t rank = shapeK_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t nodeCount = shapeK_->nodeCount();

  Vector weights(ipCount);
  Matrix grads(shapeK_->shapeFuncCount(), ipCount);
  Matrix coords(rank, nodeCount);

  nodeCoords_.resize(rank, rodNodeIdx_.size());
  allNodes_.getSomeCoords(nodeCoords_, rodNodeIdx_);

  nodeLambda_.resize(rank, rank, rodNodeIdx_.size());

  elemGrads_.resize(shapeK_->shapeFuncCount(), ipCount, elemCount);
  elemWeights_.resize(ipCount, elemCount);
  Vector lengths(elemCount);

  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    coords = nodeCoords_[elemNodes_[ie]];
    shapeK_->getShapeGradients(grads, weights, coords);
    elemGrads_[ie] = grads;
    elemWeights_[ie] = weights;
    lengths[ie] = sum(weights) / (nodeCount - 1);
  }
  material_->setElemLengths(lengths);

  curPhi_.resize(rank, nodeCount);
  ipPhiP_.resize(rank, ipCount);
  ipLambda_.resize(rank, rank, ipCount);
  ipLambdaP_.resize(rank, rank, ipCount);
  lambdaTP_.resize(rank, rank);
  skewPhiP_.resize(rank, rank);
  strainWork_.resize(dofCount, ipCount);

  massLambdaT_.resize(rank, rank);
  nodeRotMass_.resize(rank, rank);
}

void SpecialCosseratRodModel::initMass_()
{
  const idx_t rank = shapeM_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t ipCount = shapeM_->ipointCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t nodeCount = shapeM_->nodeCount();

  Matrix coords(rank, nodeCount);
  Matrix materialM(dofCount, dofCount);

  massWeights_.resize(ipCount, elemCount);
  ipMass_.resize(ipCount, elemCount);
  rotMass_.resize(rank, rank, elemCount);

  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    coords = nodeCoords_[elemNodes_[ie]];
    shapeM_->getIntegrationWeights(massWeights_[ie], coords);

    // translational mass per unit length: ρA·I is invariant under rotation
    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      material_->getMaterialMass(materialM, ie, ip);
      ipMass_(ip, ie) = materialM(0, 0);

      // (written so that a NaN is caught too)
      for (idx_t i = 0; i < rank; i++)
        for (idx_t j = 0; j < rank; j++)
          if (!(jem::numeric::abs(materialM(i, j) - (i == j ? ipMass_(ip, ie) : 0.)) <=
                1e-14 * jem::numeric::abs(ipMass_(ip, ie))))
            throw jem::IllegalInputException(getContext(), "translational material mass must be a scalar times the identity");
    }

    const double l = sum(massWeights_[ie]) / (nodeCount - 1);
    rotMass_[ie] = material_->getLumpedMass(l, ie)(ROT_PART, ROT_PART);
  }
}

//-----------------------------------------------------------------------
//  initStrain_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::initStrain_()
{
  const idx_t rank = shapeK_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t nodeCount = shapeK_->nodeCount();

  // PER ELEMENT VALUES
  Vector weights(ipCount);
  IdxVector inodes;
  Matrix coords(rank, nodeCount);
  // STRAINS
  Matrix strains(dofCount, ipCount);
  Matrix null_mat(rank, nodeCount);
  null_mat = 0.;

  matStrain0_.resize(dofCount, ipCount, elemCount);
  matStrain0_ = 0.;
  elemTwist_.resize(elemCount);
  isTwisted_.resize(elemCount);
  isTwisted_ = false;

  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    coords = nodeCoords_[inodes];
    // TEST_CONTEXT(coords)
    // TEST_CONTEXT((Cubix(LambdaN_[inodes])))
    getStrains_(strains, weights, coords, null_mat,
                Cubix(LambdaN_[inodes]), ie, false);
    matStrain0_[ie] = strains;
  }
}

//-----------------------------------------------------------------------
//   initRotation_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::initRotation_()
{
  const idx_t nodeCount = rodNodeIdx_.size();
  const idx_t elemCount = rodElems_.size();
  const idx_t elemNodes = shapeK_->nodeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  IdxVector inodes;
  Matrix node_dirs(TRANS_DOF_COUNT, nodeCount);
  Matrix ip_dirs(TRANS_DOF_COUNT, ipCount);
  Matrix coords(TRANS_DOF_COUNT, nodeCount);
  Matrix rotMat(TRANS_DOF_COUNT, TRANS_DOF_COUNT);
  Matrix oldMat(TRANS_DOF_COUNT, TRANS_DOF_COUNT);
  Matrix newMat(TRANS_DOF_COUNT, TRANS_DOF_COUNT);
  Cubix nodeLambda(TRANS_DOF_COUNT, TRANS_DOF_COUNT, nodeCount);
  Vector turnRot(ROT_DOF_COUNT);
  Vector delta_phi(TRANS_DOF_COUNT);
  Vector v(TRANS_DOF_COUNT);
  Vector e_x(TRANS_DOF_COUNT);
  Vector e_y(TRANS_DOF_COUNT);
  Vector e_z(TRANS_DOF_COUNT);
  double c;

  LambdaN_.resize(TRANS_DOF_COUNT, TRANS_DOF_COUNT, nodeCount);
  LambdaN_ = NAN;
  node_dirs = 0.;

  allNodes_.getSomeCoords(coords, rodNodeIdx_);

  // get the direction for each element //ONLY APPROXIMATION FOR
  // NON-STRAIGHT ELEMENTS
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    // REPORT(ie)
    inodes.ref(elemNodes_[ie]);

    // TEST_CONTEXT(inodes)
    node_dirs(ALL, inodes[0]) +=
        coords(ALL, inodes[1]) - coords(ALL, inodes[0]);
    for (idx_t in = 1; in < elemNodes - 1; in++)
      node_dirs(ALL, inodes[in]) +=
          coords(ALL, inodes[in + 1]) - coords(ALL, inodes[in - 1]);
    node_dirs(ALL, inodes[elemNodes - 1]) +=
        coords(ALL, inodes[elemNodes - 1]) - coords(ALL, inodes[elemNodes - 2]);
  }

  for (idx_t igiven = 0; igiven < givenNodes_.size(); igiven++)
  {
    bool found = false;
    for (idx_t in = 0; in < nodeCount; in++)
      if (rodNodeIdx_[in] == givenNodes_[igiven])
      {
        node_dirs[in] = givenDirs_[igiven];
        found = true;
      }
    if (!found)
      throw jem::IllegalInputException(getContext(), "given direction node " + String(givenNodes_[igiven]) + " is not a node of this rod");
  }

  for (idx_t in = 0; in < nodeCount; in++)
  {
    node_dirs[in] = node_dirs[in] / norm2(node_dirs[in]);
  }

  for (idx_t in = 0; in < nodeCount; in++)
  {
    if (materialYDir_.size()) // if the y-direction is given, construct
                              // the z direction and then the x-direction
    {
      e_z = node_dirs[in];
      c = dotProduct(materialYDir_, e_z);
      if (!(jem::numeric::abs(c) <= Y_DIR_TOLERANCE))
        throw jem::IllegalInputException(getContext(), String(MATERIAL_Y_DIR) + " is not perpendicular to the rod: the angle at node " +
                                                           String(rodNodeIdx_[in]) + " is " + String(acos(jem::max(-1., jem::min(c, 1.))) * 180. / M_PI) + " degrees");
      // remove what the tolerance allows, so that the rotation is exact
      e_y = materialYDir_ - c * e_z;
      e_y = e_y / norm2(e_y);
      e_x = matmul(skew(e_y), e_z);

      rotMat[0] = e_x;
      rotMat[1] = e_y;
      rotMat[2] = e_z;
    }
    else // no y-direction given
    {
      v = matmul(e3, skew(node_dirs[in]));
      c = dotProduct(node_dirs[in], e3);

      rotMat = eye();
      if (jem::numeric::abs(c + 1.0) > jem::Float::EPSILON) // 180 deg turn == point mirroring
        rotMat += skew(v) + 1 / (1 + c) * matmul(skew(v), skew(v));
      else
        rotMat *= -1.;
    }
    LambdaN_[in] = rotMat;
  }
}

void SpecialCosseratRodModel::getTangents_(const Matrix &phiP,
                                           const Matrix &nodePhi_0,
                                           const Matrix &nodeU,
                                           const idx_t ie) const
{
  curPhi_ = nodePhi_0 + nodeU;
  phiP = matmul_.matmul(curPhi_, elemGrads_[ie]);
}

void SpecialCosseratRodModel::getXi_(const Quadix &Xi,
                                     const Matrix &grads,
                                     const Matrix &phiP) const
{
  JEM_ASSERT2(Xi.size(0) == 6 && Xi.size(1) == 6, "Xi size does not match the expected size");
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const Matrix shapes = shapeK_->getShapeFunctions();

  Xi = 0.;

  // Xi_K (SVQ Eqs. 5.1, 5.3; JC Eqs. 2.13, 3.1)
  for (idx_t ip = 0; ip < ipCount; ip++)
  {
    skew(skewPhiP_, phiP[ip]);

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      for (idx_t i = 0; i < 6; i++)
        Xi(i, i, iNode, ip) = grads(iNode, ip);
      Xi(SliceFrom(3), SliceTo(3), iNode, ip) = -1. * shapes(iNode, ip) * skewPhiP_;
    }
  }
}

void SpecialCosseratRodModel::getXiTilde_(const Quadix &Xi,
                                          const Matrix &grads,
                                          const Matrix &phiP,
                                          const Quadix &genShapes,
                                          const Quadix &genShapesP) const
{
  JEM_ASSERT2(Xi.size(0) == 6 && Xi.size(1) == 6, "Xi size does not match the expected size");
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  Matrix work(3, 3); // not hot code (tangent only)

  Xi = 0.;

  // Xi-tilde_K (JC Eqs. 2.13, 3.4, 3.17)
  for (idx_t ip = 0; ip < ipCount; ip++)
  {
    skew(skewPhiP_, phiP[ip]);

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      for (idx_t i = 0; i < 3; i++)
        Xi(i, i, iNode, ip) = grads(iNode, ip);
      mul3(work, genShapes[ip][iNode].transpose(), skewPhiP_);
      Xi(SliceFrom(3), SliceTo(3), iNode, ip) = -1. * work;
      Xi(SliceFrom(3), SliceFrom(3), iNode, ip) = genShapesP[ip][iNode].transpose();
    }
  }
}

void SpecialCosseratRodModel::getStrains_(
    const Matrix &strains, const Vector &w, const Matrix &nodePhi_0,
    const Matrix &nodeU, const Cubix &nodeLambda, const idx_t ie,
    const bool spatial) const
{
  const idx_t ipCount = shapeK_->ipointCount();

  // reference shape gradients and weights, cached in initShape_
  const Matrix grads = elemGrads_[ie];
  w = elemWeights_[ie];

  getTangents_(ipPhiP_, nodePhi_0, nodeU, ie);
  shapeK_->getRotationsAndGradients(ipLambda_, ipLambdaP_, grads, nodeLambda);
  elemTwist_[ie] = shapeK_->getTwist();

  // material strains Gamma = Lambda^T phi' - Gamma_0, K = unskew(Lambda^T Lambda') - K_0 (CJ Eqs. 3.4, 3.5)
  for (idx_t ip = 0; ip < ipCount; ip++)
  {
    mul3(strains[ip][TRANS_PART], ipLambda_[ip].transpose(), ipPhiP_[ip]);
    mul3(lambdaTP_, ipLambda_[ip].transpose(), ipLambdaP_[ip]);
    strains[ip][ROT_PART] = unskew(lambdaTP_);
  }

  strains -= matStrain0_[ie];

  // spatial = Pi * material with the block-diagonal Pi = diag(Lambda, Lambda) (SVQ Eq. 4.5)
  if (spatial)
    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      mul3(strains[ip][TRANS_PART], ipLambda_[ip], strains[ip][TRANS_PART]);
      mul3(strains[ip][ROT_PART], ipLambda_[ip], strains[ip][ROT_PART]);
    }
}

void SpecialCosseratRodModel::getStrainRates_(const Matrix &rates, const Vector &velo, const idx_t ie) const
{
  const Matrix shapes = shapeK_->getShapeFunctions();
  const IdxVector inodes = elemNodes_[ie];

  // spatial rates Xi^T v (see getXi_), i.e. v' - omega x phi' and omega', then to the material frame with Pi^T
  rates = 0.;
  for (idx_t ip = 0; ip < shapeK_->ipointCount(); ip++)
  {
    skew(skewPhiP_, ipPhiP_[ip]);
    for (idx_t iNode = 0; iNode < inodes.size(); iNode++)
    {
      const IdxVector idofs = nodeDofs_[inodes[iNode]];
      for (idx_t i = 0; i < 6; i++)
        rates(i, ip) += elemGrads_(iNode, ip, ie) * velo[idofs[i]];
      for (idx_t i = 0; i < 3; i++)
        for (idx_t j = 0; j < 3; j++)
          rates(i, ip) += shapes(iNode, ip) * skewPhiP_(i, j) * velo[idofs[3 + j]];
    }
    mul3(rates[ip][TRANS_PART], ipLambda_[ip].transpose(), rates[ip][TRANS_PART]);
    mul3(rates[ip][ROT_PART], ipLambda_[ip].transpose(), rates[ip][ROT_PART]);
  }
}

void SpecialCosseratRodModel::getStresses_(
    const Matrix &stresses, const Vector &w, const Matrix &nodePhi_0,
    const Matrix &nodeU, const Cubix &nodeLambda, const idx_t ie,
    const bool spatial, const String &loadCase, const Vector &velo) const
{
  const idx_t ipCount = shapeK_->ipointCount();

  // get the (material) strains
  getStrains_(strainWork_, w, nodePhi_0, nodeU, nodeLambda, ie, false);

  for (idx_t ip = 0; ip < ipCount; ip++)
    material_->getStress(stresses[ip], strainWork_[ip], ie, ip, loadCase != "output");

  if (velo.size() > 0 && material_->getDampingTime(ie) > 0.)
  {
    getStrainRates_(strainWork_, velo, ie);
    for (idx_t ip = 0; ip < ipCount; ip++)
      material_->addViscousStress(stresses[ip], strainWork_[ip], ie, ip);
  }

  // get the (spatial) stresses with Pi = diag(Lambda, Lambda); the rotations
  // ipLambda_ were computed with the strains
  if (spatial)
  {
    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      mul3(stresses[ip][TRANS_PART], ipLambda_[ip], stresses[ip][TRANS_PART]);
      mul3(stresses[ip][ROT_PART], ipLambda_[ip], stresses[ip][ROT_PART]);
    }
  }
}

void SpecialCosseratRodModel::initElemNodes_()
{
  const idx_t nodeCount = allElems_.getElemNodeCount(rodElems_.getIndex(0));
  IdxVector ins(nodeCount);
  IdxVector rodNodes(allNodes_.size()); // all nodes -> nodes of this rod; only filled for those

  for (idx_t i = 0; i < rodNodeIdx_.size(); i++)
    rodNodes[rodNodeIdx_[i]] = i;

  elemNodes_.resize(nodeCount, rodElems_.size());
  for (idx_t ie = 0; ie < rodElems_.size(); ie++)
  {
    allElems_.getElemNodes(ins, rodElems_.getIndex(ie));
    for (idx_t i = 0; i < nodeCount; i++)
      elemNodes_(i, ie) = rodNodes[ins[i]];
  }
}

void SpecialCosseratRodModel::updNodeDofs_() const
{
  // only the nodes of this rod: column i belongs to the node rodNodeIdx_[i]
  IdxVector idofs(jtypes_.size());

  nodeDofs_.resize(jtypes_.size(), rodNodeIdx_.size());

  for (idx_t i = 0; i < rodNodeIdx_.size(); i++)
  {
    dofs_->getDofIndices(idofs, rodNodeIdx_[i], jtypes_);
    nodeDofs_[i] = idofs;
  }

  nodeDofsValid_ = true;
}

void SpecialCosseratRodModel::invalidateNodeDofs_()
{
  nodeDofsValid_ = false;
}

void SpecialCosseratRodModel::getDisplacments_(const Matrix &nodePhi_0,
                                               const Matrix &nodeU,
                                               const Cubix &nodeLambda,
                                               const Vector &disp,
                                               const IdxVector &inodes) const
{
  // TEST_CONTEXT(inodes)

  for (idx_t inode = 0; inode < inodes.size(); inode++)
  {
    nodePhi_0[inode] = nodeCoords_[inodes[inode]];
    for (idx_t i = 0; i < TRANS_DOF_COUNT; i++)
      nodeU(i, inode) = disp[nodeDofs_(i, inodes[inode])];
    nodeLambda[inode] = nodeLambda_[inodes[inode]];
  }
}

void SpecialCosseratRodModel::updNodeRotations_(const Vector &disp) const
{
  if (!nodeDofsValid_)
    updNodeDofs_();

  IdxVector idofs_rot;
  Vector rotVec(ROT_DOF_COUNT);

  for (idx_t inode = 0; inode < rodNodeIdx_.size(); inode++)
  {
    idofs_rot.ref(nodeDofs_(ROT_PART, inode));

    // the rotation dofs are a rotation vector theta: Lambda = exp(theta) Lambda_N (Lambda_N from initRotation_)
    for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
      rotVec[i] = disp[idofs_rot[i]];
    if (rotShift_.size() > 0)
      for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
        rotVec[i] -= rotShift_[idofs_rot[i]];
    expVec(nodeLambda_[inode], rotVec);
    mul3(nodeLambda_[inode], nodeLambda_[inode], LambdaN_[inode]);
  }
}

void SpecialCosseratRodModel::updateRotShift_(const Properties &globdat)
{
  // T(theta) of the additive rotation vector is singular at |theta| = 2 pi, so Newton is kept away from it: the
  // state vector keeps the total, Lambda and T use theta - shift. A new shift of 2 pi k along the reduced vector
  // leaves Lambda unchanged and is taken between load steps only, so the increments of Newton and prescribed
  // values apply to the total as before. Rods sharing a node: the first one reduces it, the others see no need.
  using jive::model::StateVector;

  const double limit = 1.5 * M_PI;

  Vector disp;
  StateVector::get(disp, dofs_, globdat);

  Vector shift;
  globdat.find(shift, SolverNames::ROT_SHIFT);

  Vector rotVec(ROT_DOF_COUNT);
  for (idx_t inode = 0; inode < nodeDofs_.size(1); inode++)
  {
    for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
    {
      const idx_t idof = nodeDofs_(TRANS_DOF_COUNT + i, inode);
      rotVec[i] = disp[idof] - (shift.size() > 0 ? shift[idof] : 0.);
    }
    const double norm = norm2(rotVec);
    if (norm <= limit)
      continue;

    if (shift.size() == 0)
    {
      shift.resize(disp.size());
      shift = 0.;
    }
    const double turns = floor((norm + M_PI) / (2. * M_PI));
    for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
      shift[nodeDofs_(TRANS_DOF_COUNT + i, inode)] += 2. * M_PI * turns / norm * rotVec[i];
  }

  if (shift.size() > 0)
  {
    globdat.set(SolverNames::ROT_SHIFT, shift);
    rotShift_.ref(shift);
  }
}

void SpecialCosseratRodModel::assemble_(MatrixBuilder &mbld,
                                        const Vector &fint,
                                        const Vector &disp,
                                        const String &loadCase) const
{
  // Tangent of JC Eq. 4.7: w Xi_I c Xi-tilde_J^T plus the geometric part, rotation columns times T(theta).
  // With It_K = N_K I it is the tangent of SVQ Eqs. 4.11-4.14.
  if (!nodeDofsValid_)
    updNodeDofs_();

  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t rank = shapeK_->globalRank();
  const Matrix shapes = shapeK_->getShapeFunctions();
  MatmulChain<double, 3> mc3;

  // PER ELEMENT VALUES
  Matrix nodeU(rank, nodeCount);
  Matrix nodePhi_0(rank, nodeCount);
  Cubix nodeLambda(rank, rank, nodeCount);
  Matrix stress(dofCount, ipCount);
  Vector weights(ipCount);
  Quadix XI(dofCount, dofCount, nodeCount, ipCount);
  Quadix XItilde(dofCount, dofCount, nodeCount, ipCount);
  Quadix genShapes(rank, rank, nodeCount, ipCount);
  Quadix genShapesP(rank, rank, nodeCount, ipCount);
  Matrix PI(dofCount, dofCount);
  Matrix materialC(dofCount, dofCount);
  Matrix spatialC(dofCount, dofCount);
  Cubix nodeExpTangent(rank, rank, nodeCount);
  Vector rotVec(ROT_DOF_COUNT);
  Matrix skewN(rank, rank);
  Matrix skewM(rank, rank);
  Matrix skewPhiP(rank, rank);

  // DOF INDICES
  IdxVector inodes;
  IdxVector Idofs(dofCount);
  IdxVector Jdofs(dofCount);

  // HELPERS
  Matrix blockK(dofCount, dofCount);

  // iterate through the elements
  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    // get nice Positions
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    // spatial stresses; also fills ipPhiP_ and ipLambda_ of this element
    getStresses_(stress, weights, nodePhi_0, nodeU, nodeLambda, ie, true, loadCase);
    getXi_(XI, elemGrads_[ie], ipPhiP_);
    if (!symOnly_)
    {
      shapeK_->getGeneralisedShapeFunctions(genShapes, genShapesP, elemGrads_[ie], nodeLambda);
      getXiTilde_(XItilde, elemGrads_[ie], ipPhiP_, genShapes, genShapesP);

      // T(theta) of the nodes: d spin = T(theta) d theta
      for (idx_t Jnode = 0; Jnode < nodeCount; Jnode++)
      {
        Jdofs.ref(nodeDofs_[inodes[Jnode]]);
        for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
          rotVec[i] = disp[Jdofs[TRANS_DOF_COUNT + i]];
        if (rotShift_.size() > 0)
          for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
            rotVec[i] -= rotShift_[Jdofs[TRANS_DOF_COUNT + i]];
        expTangent(nodeExpTangent[Jnode], rotVec);
      }
    }

    // iterate through the integration Points
    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      // spatial stiffness c = Pi C Pi^T (SVQ Eqs. 4.5, 4.11)
      material_->getMaterialStiff(materialC, ie, ip);
      PI = 0.;
      PI(TRANS_PART, TRANS_PART) = ipLambda_[ip];
      PI(ROT_PART, ROT_PART) = ipLambda_[ip];
      spatialC = mc3.matmul(PI, materialC, PI.transpose());

      // spatial forces n and moments m, and the tangent phi'
      skew(skewN, stress[ip][TRANS_PART]);
      skew(skewM, stress[ip][ROT_PART]);
      skew(skewPhiP, ipPhiP_[ip]);

      for (idx_t Inode = 0; Inode < nodeCount; Inode++)
      {
        Idofs.ref(nodeDofs_[inodes[Inode]]);
        const double NI = shapes(Inode, ip);
        const double dNI = elemGrads_[ie](Inode, ip);

        for (idx_t Jnode = 0; Jnode < nodeCount; Jnode++)
        {
          Jdofs.ref(nodeDofs_[inodes[Jnode]]);

          if (symOnly_)
          {
            // symmetric approximation: material part w Xi_I c Xi_J^T only
            blockK = weights[ip] * mc3.matmul(XI[ip][Inode], spatialC, XI[ip][Jnode].transpose());
          }
          else
          {
            const Matrix genShapeJ = genShapes[ip][Jnode];
            const double dNJ = elemGrads_[ie](Jnode, ip);

            // material part w Xi_I c Xi-tilde_J^T (SVQ Section 5.1.2)
            blockK = weights[ip] * mc3.matmul(XI[ip][Inode], spatialC, XItilde[ip][Jnode].transpose());

            // geometric part: n and m rotate with the cross section (spin It_J of node J), phi' changes in Xi_I
            blockK(TRANS_PART, ROT_PART) -= weights[ip] * dNI * matmul(skewN, genShapeJ);
            blockK(ROT_PART, TRANS_PART) += weights[ip] * NI * dNJ * skewN;
            blockK(ROT_PART, ROT_PART) += weights[ip] * (NI * mc3.matmul(skewPhiP, skewN, genShapeJ) - dNI * matmul(skewM, genShapeJ));

            // from spin to rotation-vector columns
            blockK(ALL, ROT_PART) = matmul(blockK(ALL, ROT_PART).clone(), nodeExpTangent[Jnode]);
          }
          mbld.addBlock(Idofs, Jdofs, blockK);
        }
        fint[Idofs] += weights[ip] * matmul(XI[ip][Inode], stress[ip]);
      }
    }
  }
}

void SpecialCosseratRodModel::assemble_(const Vector &fint,
                                        const Vector &disp,
                                        const String &loadCase,
                                        const Vector &velo) const
{
  if (!nodeDofsValid_)
    updNodeDofs_();

  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t rank = shapeK_->globalRank();
  MatmulChain<double, 3> mc3;

  // PER ELEMENT VALUES
  Matrix nodeU(rank, nodeCount);
  Matrix nodePhi_0(rank, nodeCount);
  Cubix nodeLambda(rank, rank, nodeCount);
  Matrix stress(dofCount, ipCount);
  Vector weights(ipCount);
  Quadix XI(dofCount, dofCount, nodeCount, ipCount);
  // DOF INDICES
  IdxVector inodes;
  IdxVector Idofs(dofCount);

  // iterate through the elements
  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    // get the nice positions
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    // TEST_CONTEXT(inodes)
    // TEST_CONTEXT(nodePhi_0)
    // TEST_CONTEXT(nodeU)
    // TEST_CONTEXT(nodeLambda)

    // spatial stresses; also fills ipPhiP_ and ipLambda_ of this element
    getStresses_(stress, weights, nodePhi_0, nodeU, nodeLambda, ie, true, loadCase, velo);
    // internal force with the test functions N_K (JC Eq. 4.3)
    getXi_(XI, elemGrads_[ie], ipPhiP_);

    // iterate through the integration Points
    for (idx_t ip = 0; ip < ipCount; ip++)
    {
      for (idx_t Inode = 0; Inode < nodeCount; Inode++)
      {
        Idofs.ref(nodeDofs_[inodes[Inode]]);

        // fint[Idofs] += weights[ip] * XI * stress without temporaries
        const jem::Array<double, 2> xi = XI[ip][Inode];
        for (idx_t i = 0; i < dofCount; i++)
        {
          double sum = 0.;
          for (idx_t j = 0; j < dofCount; j++)
            sum += xi(i, j) * stress(j, ip);
          fint[Idofs[i]] += weights[ip] * sum;
        }
      }
    }
  }
}

void SpecialCosseratRodModel::assembleGyro_(const Vector &fgyro,
                                            const Vector &velo,
                                            const Ref<AbstractMatrix> mass) const
{

  if (!nodeDofsValid_)
    updNodeDofs_();
  IdxVector idofs;
  Vector temp; // M*velo, only without the sparse structure
  Vector omega(ROT_DOF_COUNT);
  Vector Theta_omega(ROT_DOF_COUNT);
  Vector gyro(ROT_DOF_COUNT);
  Matrix omegaSkew(ROT_DOF_COUNT, ROT_DOF_COUNT);

  // only the rotational rows of M*velo are needed, so use the sparse
  // structure directly instead of a full matrix-vector product
  jive::algebra::SparseMatrixObject *sparse =
      dynamic_cast<jive::algebra::SparseMatrixObject *>(mass.get());

  IdxVector rowOffsets, colIndices;
  Vector values;
  if (sparse)
  {
    rowOffsets.ref(sparse->getRowOffsets());
    colIndices.ref(sparse->getColumnIndices());
    values.ref(sparse->getValues());
  }
  else
  {
    temp.resize(velo.size());
    mass->matmul(temp, velo);
  }

  for (idx_t inode = 0; inode < rodNodeIdx_.size(); inode++)
  {
    idofs.ref(nodeDofs_(ROT_PART, inode));

    if (sparse)
    {
      for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
      {
        double sum = 0.;
        const idx_t irow = idofs[i];
        for (idx_t k = rowOffsets[irow]; k < rowOffsets[irow + 1]; k++)
          sum += values[k] * velo[colIndices[k]];
        Theta_omega[i] = sum;
      }
    }
    else
    {
      Theta_omega = temp[idofs];
    }

    omega = velo[idofs];
    skew(omegaSkew, omega);
    mul3(gyro, omegaSkew, Theta_omega);
    fgyro[idofs] += gyro;
  }
}

void SpecialCosseratRodModel::assembleM_(MatrixBuilder &mbld, Vector &disp, bool lumped) const
{
  // REPORT(JEM_FUNC)
  const idx_t dofCount = dofs_->typeCount();
  const idx_t nodeCount = shapeM_->nodeCount();
  const idx_t elemCount = rodElems_.size();
  const idx_t rank = shapeM_->globalRank();

  // PER ELEMENT VALUES
  IdxVector inodes;
  IdxVector idofs(dofCount);
  IdxVector jdofs(dofCount);

  Cubix nodeLambda(rank, rank, nodeCount);
  Quadix elemMass(dofCount, dofCount, nodeCount, nodeCount);

  // iterate through the elements
  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    for (idx_t inode = 0; inode < nodeCount; inode++)
      nodeLambda[inode] = nodeLambda_[inodes[inode]];
    getElemMass_(elemMass, nodeLambda, ie, lumped);

    for (idx_t inode = 0; inode < nodeCount; inode++)
    {
      idofs.ref(nodeDofs_[inodes[inode]]);
      for (idx_t jnode = 0; jnode < nodeCount; jnode++)
      {
        if (lumped && jnode != inode) // lumped: block diagonal
          continue;

        jdofs.ref(nodeDofs_[inodes[jnode]]);
        mbld.addBlock(idofs, jdofs, elemMass[jnode][inode]);
      }
    }
  }
}

//-----------------------------------------------------------------------
//   getElemMass_
//-----------------------------------------------------------------------
void SpecialCosseratRodModel::getElemMass_(const Quadix &elemMass,
                                           const Cubix &nodeLambda,
                                           const idx_t ie,
                                           const bool lumped) const
{
  const idx_t nodeCount = shapeM_->nodeCount();
  const idx_t ipCount = shapeM_->ipointCount();
  const Matrix shapes = shapeM_->getShapeFunctions();

  elemMass = 0.;

  for (idx_t inode = 0; inode < nodeCount; inode++)
  {
    for (idx_t jnode = 0; jnode < nodeCount; jnode++)
    {
      // lumped: row sum of the consistent mass (partition of unity), block diagonal
      if (lumped && jnode != inode)
        continue;

      double transMass = 0.;
      for (idx_t ip = 0; ip < ipCount; ip++)
        transMass += massWeights_(ip, ie) * shapes(inode, ip) * (lumped ? 1. : shapes(jnode, ip)) * ipMass_(ip, ie);
      for (idx_t i = 0; i < TRANS_DOF_COUNT; i++)
        elemMass(i, i, inode, jnode) = transMass;
    }

    // node rotational inertia Λ_N·J·Λ_Nᵀ, formed as Λ_N·(J·Λ_Nᵀ)
    mul3(massLambdaT_, rotMass_[ie], nodeLambda[inode].transpose());
    mul3(nodeRotMass_, nodeLambda[inode], massLambdaT_);
    const double share = (inode == 0 || inode == nodeCount - 1) ? 2. : 1.;
    for (idx_t j = 0; j < ROT_DOF_COUNT; j++)
      for (idx_t i = 0; i < ROT_DOF_COUNT; i++)
        elemMass(TRANS_DOF_COUNT + i, TRANS_DOF_COUNT + j, inode, inode) = nodeRotMass_(i, j) / share;
  }
}

//-----------------------------------------------------------------------
//   highest element frequency
//-----------------------------------------------------------------------
double SpecialCosseratRodModel::getMaxFrequency_(const bool lumped) const
{
  Matrix materialC(dofs_->typeCount(), dofs_->typeCount());
  double omega2Max = 0.;

  for (idx_t ie = 0; ie < rodElems_.size(); ie++)
  {
    material_->getMaterialStiff(materialC, ie, 0);

    double omega2 = hasClosedFrequency_(materialC, ie) ? getClosedFrequencySquared_(materialC, ie, lumped)
                                                       : getEigenFrequencySquared_(materialC, ie, lumped);
    const double dampTime = material_->getDampingTime(ie);
    if (dampTime > 0.)
      omega2 *= pow(jive_helpers::getDampedFactor(0.5 * sqrt(omega2) * dampTime), 2);
    omega2Max = jem::max(omega2Max, omega2);
  }

  return sqrt(omega2Max);
}

bool SpecialCosseratRodModel::hasClosedFrequency_(const Matrix &materialC, const idx_t ie) const
{
  if (shapeK_->nodeCount() != 2 || shapeK_->ipointCount() != 1)
    return false;

  for (idx_t i = 0; i < materialC.size(0); i++)
    for (idx_t j = 0; j < materialC.size(1); j++)
      if (i != j && jem::numeric::abs(materialC(i, j)) > 0.)
        return false;

  // the reference strain Gamma_0 is a unit vector: its component along director 3 is the cosine of the angle
  if (matStrain0_(2, 0, ie) <= 1. - 1e-8)
    return false;

  // no reference curvature: the nodal frames are aligned with the element, not only the midpoint frame
  // (rotation across the element below 1e-4, the same size as the cosine above)
  double turn = 0.;
  for (idx_t i = TRANS_DOF_COUNT; i < TRANS_DOF_COUNT + ROT_DOF_COUNT; i++)
    turn += matStrain0_(i, 0, ie) * matStrain0_(i, 0, ie);

  return sqrt(turn) * elemWeights_(0, ie) < 1e-4;
}

double SpecialCosseratRodModel::getClosedFrequencySquared_(const Matrix &materialC, const idx_t ie, const bool lumped) const
{
  const Matrix unitMass = material_->getLumpedMass(1., ie); // inertia per length
  for (idx_t i = 0; i < unitMass.size(0); i++)
    if (unitMass(i, i) <= 0.)
      return std::numeric_limits<double>::infinity(); // massless: no bound

  const double l = elemWeights_(0, ie);
  const double m = unitMass(0, 0);
  const double kTrans = (lumped ? 4. : 12.) / (l * l);
  const double kRot = 4. / (l * l); // the rotational inertia is lumped for both mass types

  // axial, then the two shear modes coupled with the section rotation, bending and torsion
  double omega2 = kTrans * materialC(2, 2) / m;
  omega2 = jem::max(omega2, materialC(0, 0) * (1. / unitMass(4, 4) + kTrans / m));
  omega2 = jem::max(omega2, materialC(1, 1) * (1. / unitMass(3, 3) + kTrans / m));
  for (idx_t i = TRANS_DOF_COUNT; i < TRANS_DOF_COUNT + ROT_DOF_COUNT; i++)
    omega2 = jem::max(omega2, kRot * materialC(i, i) / unitMass(i, i));

  return omega2;
}

double SpecialCosseratRodModel::getEigenFrequencySquared_(const Matrix &materialC, const idx_t ie, const bool lumped) const
{
  // once per element at the start of a run: not hot code
  const idx_t rank = shapeK_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t size = dofCount * nodeCount;
  MatmulChain<double, 3> mc3;

  const IdxVector inodes = elemNodes_[ie];
  Matrix coords(rank, nodeCount);
  coords = nodeCoords_[inodes];
  const Cubix nodeLambda(LambdaN_[inodes]);

  // strain operator of the undeformed element
  const Matrix grads = elemGrads_[ie];
  const Matrix phiP(matmul(coords, grads));
  Cubix ipLambda(rank, rank, ipCount);
  Cubix ipLambdaP(rank, rank, ipCount);
  Quadix XI(dofCount, dofCount, nodeCount, ipCount);
  shapeK_->getRotationsAndGradients(ipLambda, ipLambdaP, grads, nodeLambda);
  getXi_(XI, grads, phiP);

  Matrix stiff(size, size);
  Matrix mass(size, size);
  Matrix PI(dofCount, dofCount);
  Matrix spatialC(dofCount, dofCount);
  Quadix elemMass(dofCount, dofCount, nodeCount, nodeCount);
  stiff = 0.;

  // material stiffness, as assemble_ with symmetric_tanget_stiffness
  for (idx_t ip = 0; ip < ipCount; ip++)
  {
    PI = 0.;
    PI(TRANS_PART, TRANS_PART) = ipLambda[ip];
    PI(ROT_PART, ROT_PART) = ipLambda[ip];
    spatialC = mc3.matmul(PI, materialC, PI.transpose());

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
      for (idx_t jNode = 0; jNode < nodeCount; jNode++)
        stiff(jem::SliceFromTo(iNode * dofCount, (iNode + 1) * dofCount),
              jem::SliceFromTo(jNode * dofCount, (jNode + 1) * dofCount)) +=
            elemWeights_(ip, ie) * mc3.matmul(XI[ip][iNode], spatialC, XI[ip][jNode].transpose());
  }

  getElemMass_(elemMass, nodeLambda, ie, lumped);
  for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    for (idx_t jNode = 0; jNode < nodeCount; jNode++)
      mass(jem::SliceFromTo(iNode * dofCount, (iNode + 1) * dofCount),
           jem::SliceFromTo(jNode * dofCount, (jNode + 1) * dofCount)) = elemMass[jNode][iNode];

  // K v = omega^2 M v with M = L L^T: omega^2 are the eigenvalues of L^-1 K L^-T
  if (!jem::numeric::Cholesky::factor(mass))
    return std::numeric_limits<double>::infinity(); // singular mass (a rod without density): no bound
  jem::numeric::Cholesky::fsub(stiff, mass);
  jem::numeric::Cholesky::fsubt(stiff, mass);

  Vector eigenValues(size);
  jem::numeric::EigenUtils::symSolve(eigenValues, stiff);

  double omega2 = 0.;
  for (idx_t i = 0; i < size; i++)
    omega2 = jem::max(omega2, eigenValues[i]);

  return omega2;
}

void SpecialCosseratRodModel::getPotentialEnergy_(XTable &energy_table, const Vector &table_weights, const Vector &disp, const String &name) const
{
  const idx_t elemCount = rodElems_.size();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t rank = shapeK_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t jCol = energy_table.addColumn(name);

  // PER ELEMENT VALUES
  Matrix nodeU(rank, nodeCount);
  Matrix nodePhi_0(rank, nodeCount);
  Cubix nodeLambda(rank, rank, nodeCount);
  Matrix strain(dofCount, ipCount);
  Matrix stress(dofCount, ipCount);
  Vector weights(ipCount);
  Matrix shapes(shapeK_->shapeFuncCount(), ipCount);
  // DOF INDICES
  IdxVector inodes;

  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    getStrains_(strain, weights, nodePhi_0, nodeU, nodeLambda, ie, false);
    getStresses_(stress, weights, nodePhi_0, nodeU, nodeLambda, ie, false, "output");

    shapes = shapeK_->getShapeFunctions();

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      for (idx_t ip = 0; ip < ipCount; ip++)
      {
        energy_table.addValue(rodNodeIdx_[inodes[iNode]], jCol, shapes(iNode, ip) * weights[ip] * material_->getPotentialEnergy(ie, ip));
        table_weights[rodNodeIdx_[inodes[iNode]]] = 1.;
      }
    }
  }
}

void SpecialCosseratRodModel::checkTwist_(const Properties &globdat)
{
  for (idx_t ie = 0; ie < rodElems_.size(); ie++)
  {
    if (isTwisted_[ie] || elemTwist_[ie] * 180. / M_PI < TWIST_LIMIT)
      continue;

    isTwisted_[ie] = true;
    if (twistedCount_++ == 0)
    {
      globdat.find(twistTime_, Globdat::TIME);
      jem::System::warn() << myName_ << " : the nodes of element " << allElems_.getElemID(rodElems_.getIndex(ie))
                          << " are twisted by " << elemTwist_[ie] * 180. / M_PI << " degrees at t = " << twistTime_
                          << ". At 180 degrees the energy jumps; use a finer mesh (reported once per rod)\n";
    }
  }
}

void SpecialCosseratRodModel::getEnergies_(double &E_pot, double &E_diss, double &viscPower) const
{
  const idx_t elemCount = rodElems_.size();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();

  E_pot = 0.;
  E_diss = 0.;
  viscPower = 0.;

  const Matrix shapes = shapeK_->getShapeFunctions();

  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      for (idx_t ip = 0; ip < ipCount; ip++)
      {
        const double weight = elemWeights_(ip, ie) * shapes(iNode, ip);
        E_pot += weight * material_->getPotentialEnergy(ie, ip);
        E_diss += weight * material_->getDissipatedEnergy(ie, ip);
        viscPower += weight * material_->getViscousPower(ie, ip);
      }
    }
  }
}

void SpecialCosseratRodModel::getDissipatedEnergy_(XTable &energy_table, const Vector &table_weights, const Vector &disp) const
{
  const idx_t elemCount = rodElems_.size();
  const idx_t ipCount = shapeK_->ipointCount();
  const idx_t nodeCount = shapeK_->nodeCount();
  const idx_t rank = shapeK_->globalRank();
  const idx_t dofCount = dofs_->typeCount();
  const idx_t jCol = energy_table.addColumn("dissipatedEnergy");

  // PER ELEMENT VALUES
  Matrix nodeU(rank, nodeCount);
  Matrix nodePhi_0(rank, nodeCount);
  Cubix nodeLambda(rank, rank, nodeCount);
  Matrix strain(dofCount, ipCount);
  Matrix stress(dofCount, ipCount);
  Vector weights(ipCount);
  Matrix shapes(shapeK_->shapeFuncCount(), ipCount);
  // DOF INDICES
  IdxVector inodes;

  updNodeRotations_(disp);
  for (idx_t ie = 0; ie < elemCount; ie++)
  {
    inodes.ref(elemNodes_[ie]);
    getDisplacments_(nodePhi_0, nodeU, nodeLambda, disp, inodes);

    getStrains_(strain, weights, nodePhi_0, nodeU, nodeLambda, ie, false);
    getStresses_(stress, weights, nodePhi_0, nodeU, nodeLambda, ie, false, "output");

    shapes = shapeK_->getShapeFunctions();

    for (idx_t iNode = 0; iNode < nodeCount; iNode++)
    {
      for (idx_t ip = 0; ip < ipCount; ip++)
      {
        energy_table.addValue(rodNodeIdx_[inodes[iNode]], jCol, shapes(iNode, ip) * weights[ip] * material_->getDissipatedEnergy(ie, ip));
        table_weights[rodNodeIdx_[inodes[iNode]]] = 1.;
      }
    }
  }
}

//-----------------------------------------------------------------------
//   makeNew
//-----------------------------------------------------------------------

Ref<Model> SpecialCosseratRodModel::makeNew

    (const String &name, const Properties &conf, const Properties &props,
     const Properties &globdat)

{
  return newInstance<SpecialCosseratRodModel>(name, conf, props, globdat);
}

//-----------------------------------------------------------------------
//   declareSpecialCosseratRodModel
//-----------------------------------------------------------------------

// Registers the SpecialCosseratRodModel class with the ModelFactory.

void SpecialCosseratRodModel::declare()
{
  using jive::model::ModelFactory;

  ModelFactory::declare(TYPE_NAME, &makeNew);
}
