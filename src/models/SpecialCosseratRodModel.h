/**
 * @file SpecialCosseratRodModel.h
 * @author Til Gärtner
 * @brief Special Cosserat rod model implementation
 *
 * This model implements a special Cosserat rod finite element formulation
 * (also called Simo-Reissner rod or nonlinear Timoshenko beam).
 * It provides geometrically exact rod kinematics with rotational and
 * translational degrees of freedom.
 */

#pragma once

#include <jem/base/Object.h>

#include <materials/Material.h>
#include <materials/MaterialFactory.h>

#include <jem/base/Array.h>
#include <jem/base/IllegalInputException.h>
#include <jem/base/System.h>
#include <jem/base/Float.h>
#include <jem/numeric/Quaternion.h>
#include <jem/numeric/algebra.h>
#include <jem/numeric/algebra/Cholesky.h>
#include <jem/numeric/algebra/EigenUtils.h>
#include <jem/numeric/algebra/matmul.h>
#include <jem/util/Event.h>
#include <jem/util/Properties.h>
#include <jem/util/StringUtils.h>

#include <jive/Array.h>
#include <jive/algebra/AbstractMatrix.h>
#include <jive/algebra/FlexMatrixBuilder.h>
#include <jive/algebra/MatrixBuilder.h>
#include <jive/app/Names.h>
#include <jive/fem/ElementGroup.h>
#include <jive/fem/ElementSet.h>
#include <jive/fem/NodeGroup.h>
#include <jive/fem/NodeSet.h>
#include <jive/geom/ShapeFactory.h>
#include <jive/geom/StdShape.h>
#include <jive/implict/SolverInfo.h>
#include <jive/model/Actions.h>
#include <jive/model/Model.h>
#include <jive/model/ModelFactory.h>
#include <jive/model/StateVector.h>
#include <jive/util/Assignable.h>
#include <jive/util/Globdat.h>
#include <jive/util/Printer.h>
#include <jive/util/XDofSpace.h>
#include <jive/util/XTable.h>
#include <jive/util/utilities.h>

#include <math.h>

#include "misc/Line3D.h"
#include "utils/helpers.h"
#include "utils/testing.h"

using jem::Slice;
using jem::SliceFrom;
using jem::numeric::matmul;
using jem::numeric::MatmulChain;
using jem::numeric::norm2;
using jem::numeric::Quaternion;
using jem::util::Properties;

using jive::BoolVector;
using jive::IdxMatrix;
using jive::algebra::AbstractMatrix;
using jive::algebra::FlexMBuilder;
using jive::algebra::MatrixBuilder;
using jive::fem::ElementGroup;
using jive::fem::ElementSet;
using jive::fem::newNodeGroup;
using jive::fem::NodeGroup;
using jive::fem::NodeSet;
using jive::geom::IShape;
using jive::geom::ShapeFactory;
using jive::model::Model;
using jive::util::Assignable;
using jive::util::DofSpace;
using jive::util::Globdat;
using jive::util::joinNames;
using jive::util::XDofSpace;
using jive::util::XTable;

using jive_helpers::e3;
using jive_helpers::expVec;
using jive_helpers::eye;
using jive_helpers::skew;
using jive_helpers::unskew;
using jive_helpers::vec2mat;

//-----------------------------------------------------------------------
//   class SpecialCosseratRodModel
//-----------------------------------------------------------------------

/// @class SpecialCosseratRodModel
/// @brief Special Cosserat rod finite element model with geometrically exact kinematics
///
/// The SpecialCosseratRodModel implements a geometrically exact rod formulation
/// based on the Cosserat theory (Simo-Reissner rod). It features 6 DOF per node
/// (3 translational + 3 rotational) and supports large deformations, rotations,
/// and complex material behavior including plasticity.
///
/// Features:
/// - Geometrically exact rod kinematics with 6 DOF per node
/// - Large deformation and rotation capabilities
/// - Material integration with plasticity support
/// - Hinge connection modeling
/// - Gyroscopic effects for dynamic analysis
/// - Initial strain and rotation specification
/// - Energy calculation (potential and dissipated)
/// - Strain and stress output tables
///
/// Structure: Line3D interpolates; this class holds the rod theory (strains, Xi, Pi, tangent) and the assembly; the
/// rod materials hold the constitutive law. Notation of SVQ (N_K, Xi, Pi = diag(Lambda, Lambda), c = Pi C Pi^T,
/// r = (n, m)); Lambda_r, psi_K, It_K and the abbreviations SVQ, CJ, JC as in Line3D.
///
/// Kinematics: nodal rotation dofs are a rotation vector theta, Lambda = exp(theta) Lambda_N (Lambda_N: initial frame,
/// material axis 3 along the rod); strains Gamma = Lambda^T phi' - Gamma_0, K = unskew(Lambda^T Lambda') - K_0
/// (CJ Eqs. 3.4, 3.5). Petrov-Galerkin element of JC: internal force with the test functions N_K (getXi_, JC Eq. 4.3),
/// moments conjugate to spatial spins; tangent along the trial functions It_K (getXiTilde_, JC Eq. 4.7), rotation
/// columns times T(theta) (jive_helpers::expTangent) because the nonlinear solvers add their increments to theta.
///
/// @see [Reissner (1981)](https://doi.org/10.1007/BF00946983)
/// @see [Simo, Vu-Quoc (1986)](https://doi.org/10.1016/0045-7825(86)90079-4)
/// @see [Crisfield, Jelenić (1999)](https://doi.org/10.1098/rspa.1999.0352)
/// @see [Jelenić, Crisfield (1999)](https://doi.org/10.1016/S0045-7825(98)00249-7)
/// @see [Antman (2005)](https://doi.org/10.1007/0-387-27649-1)
/// @see [Eugster (2015)](https://doi.org/10.1007/978-3-319-16495-3)
class SpecialCosseratRodModel : public Model
{
 public:
  /// @name Property identifiers
  /// @{
  static const char *TYPE_NAME;         ///< Model type name
  static const char *TRANS_DOF_DEFAULT; ///< Default translational DOF prefix
  static const char *ROT_DOF_DEFAULT;   ///< Default rotational DOF prefix
  static const char *TRANS_DOF_NAMES;   ///< Translational DOF names property
  static const char *ROT_DOF_NAMES;     ///< Rotational DOF names property
  static const char *SYMMETRIC_ONLY;    ///< Symmetric tangent stiffness property
  static const char *MATERIAL_Y_DIR;    ///< Material y-direction property
  static const char *GIVEN_NODES;       ///< Given direction nodes property
  static const char *GIVEN_DIRS;        ///< Given directions property
  static const char *HINGES;            ///< Hinges property
  /// @}

  /// @name DOF constants
  /// @{
  static const idx_t TRANS_DOF_COUNT; ///< Number of translational DOFs
  static const idx_t ROT_DOF_COUNT;   ///< Number of rotational DOFs
  static const double TWIST_LIMIT;    ///< Warn above this rotation between the nodes of an element [degrees]
  static const double Y_DIR_TOLERANCE; ///< Allowed error of material_ey: of its length, and of the right angle to the rod (about 1 degree)
  static const Slice TRANS_PART;      ///< Translational DOF slice
  static const Slice ROT_PART;        ///< Rotational DOF slice
  /// @}

  JEM_DECLARE_CLASS(SpecialCosseratRodModel, Model);

  /// @brief Constructor
  /// @param[in] name  Model name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  explicit SpecialCosseratRodModel(const String &name,
                                   const Properties &conf,
                                   const Properties &props,
                                   const Properties &globdat);

  /// @brief Handle model actions
  /// @param[in] action  Action name
  /// @param[in] params  Action parameters
  /// @param[in] globdat  Global data container
  /// @return true if action was handled
  virtual bool takeAction(const String &action,
                          const Properties &params,
                          const Properties &globdat) override;

  /// @brief Create new SpecialCosseratRodModel instance
  /// @param[in] name  Model name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  /// @return New model instance
  static Ref<Model> makeNew(const String &name,
                            const Properties &conf,
                            const Properties &props,
                            const Properties &globdat);

  /// @brief Declare model type to factory
  static void declare();

 private:
  /// @brief Assemble stiffness matrix and internal forces
  /// @param[in,out] mbld  Tangent stiffness matrix builder
  /// @param[in,out] fint  Internal force vector
  /// @param[in] disp  Current DOF values
  /// @param[in] loadCase  Load case identifier
  void assemble_(MatrixBuilder &mbld,
                 const Vector &fint,
                 const Vector &disp,
                 const String &loadCase = "") const;

  /// @brief Construct internal force vector only
  /// @param[in,out] fint  Internal force vector
  /// @param[in] disp  Current DOF values
  /// @param[in] loadCase  Load case identifier
  /// @param[in] velo  Current DOF velocities, for the damping (empty: none)
  void assemble_(const Vector &fint,
                 const Vector &disp,
                 const String &loadCase,
                 const Vector &velo) const;

  /// @brief Construct gyroscopic forces (omega x Theta*omega)
  /// @param[in,out] fint  Gyroscopic force vector
  /// @param[in] velo  Current DOF velocities
  /// @param[in] mass  Current mass matrix
  void assembleGyro_(const Vector &fint,
                     const Vector &velo,
                     const Ref<AbstractMatrix> mass) const;

  /// @brief Assemble mass matrix
  /// @param[in,out] mbld  Mass matrix builder
  /// @param[in] disp  Current DOF values
  /// @param[in] lumped  Translational mass lumped (row sum of the consistent mass, block diagonal matrix)
  void assembleM_(MatrixBuilder &mbld,
                  Vector &disp,
                  bool lumped) const;

  /// @brief Mass of one element, used by assembleM_ and getEigenFrequencySquared_
  /// @param[out] elemMass  Blocks of the node pairs, elemMass[jnode][inode], 6 x 6
  /// @param[in] nodeLambda  Node rotations
  /// @param[in] ie  Element index
  /// @param[in] lumped  Translational mass lumped, blocks of different nodes are zero
  void getElemMass_(const Quadix &elemMass,
                    const Cubix &nodeLambda,
                    const idx_t ie,
                    const bool lumped) const;

  /// @brief Highest element frequency of this rod, an upper bound for that of the assembled rod
  /// @details Undeformed geometry, elastic section stiffness. (Flanagan, Belytschko 1984, J. Appl. Mech. 51)
  /// With curved 3D reference frames the element tangent is not symmetric; the bound uses its symmetric form
  /// (Xi C Xi^T), which can lie about 1 % below the spectral radius of the tangent (helix, 45 degrees per element).
  /// Damping of the material raises it, so that 2 / omega is still the critical LeapFrog step (getDampedFactor).
  /// @param[in] lumped  Translational mass lumped
  /// @return Frequency [rad/s], infinite if an element has no mass
  double getMaxFrequency_(const bool lumped) const;

  /// @brief Check for getClosedFrequencySquared_: 2 nodes, 1 integration point, diagonal stiffness, nodal frames and director 3 along the element
  /// @param[in] materialC  Section stiffness of the element
  /// @param[in] ie  Element index
  bool hasClosedFrequency_(const Matrix &materialC,
                           const idx_t ie) const;

  /// @brief Squared highest element frequency in closed form (shear-rotation, axial, bending or torsion mode)
  /// @param[in] materialC  Section stiffness of the element
  /// @param[in] ie  Element index
  /// @param[in] lumped  Translational mass lumped
  double getClosedFrequencySquared_(const Matrix &materialC,
                                    const idx_t ie,
                                    const bool lumped) const;

  /// @brief Squared highest element frequency from the eigenvalue problem of the element
  /// @param[in] materialC  Section stiffness of the element
  /// @param[in] ie  Element index
  /// @param[in] lumped  Translational mass lumped
  double getEigenFrequencySquared_(const Matrix &materialC,
                                   const idx_t ie,
                                   const bool lumped) const;

  /// @brief Fill table with strain values per element
  /// @param[out] strain_table  Output strain table
  /// @param[in,out] weights  Table weights
  /// @param[in] disp  Current displacements
  /// @param[in] mat_vals  flag for the material frame of reference
  /// @note If mat_vals is true, the strain values are in the material frame of
  /// reference, otherwise in the spatial frame of reference
  void getStrainTable_(XTable &strain_table,
                       const Vector &weights,
                       const Vector &disp,
                       const bool mat_vals = false);

  /// @brief Fill table with material/plastic strain values per element
  /// @param[out] mat_table  Output material table
  /// @param[in,out] weights  Table weights
  /// @param[in] name  Table name
  void getMaterialTable_(XTable &mat_table,
                         const Vector &weights,
                         const String &name);

  /// @brief Fill table with stress values per element
  /// @param[out] stress_table  Output stress table
  /// @param[in,out] weights  Table weights
  /// @param[in] disp  Current displacements
  /// @param[in] mat_vals  flag for the material frame of reference
  /// @note If mat_vals is true, the strain values are in the material frame of
  /// reference, otherwise in the spatial frame of reference
  void getStressTable_(XTable &stress_table,
                       const Vector &weights,
                       const Vector &disp,
                       const bool mat_vals = false);

  /// @brief Initialize rotation of elements
  void initRotation_();

  /// @brief Static runs: update the shift between the total and the reduced rotation vector of the nodes
  /// @details Called before every load step once a tangent was requested. Lambda and T(theta) use the reduced
  /// vector, |theta - shift| <= 3 pi/2 at the start of a load step, so T stays regular past 2 pi. The state vector
  /// keeps the total: prescribed values and outputs are total values, and beyond the limit exp(total) is no longer
  /// the node rotation when the axis has changed. A shift is shared through SolverNames::ROT_SHIFT.
  /// @param[in] globdat  Global data container
  void updateRotShift_(const Properties &globdat);

  /// @brief Cache the reference shape gradients and integration weights of the elements
  /// @details They only depend on the undeformed node positions, so they are
  /// computed once here and not again in every force evaluation. Also creates
  /// the work arrays (see the note in utils/helpers.h).
  void initShape_();

  /// @brief Store the constant part of the element masses (reference geometry and material)
  /// @details The material mass and inertia must not change after this call.
  void initMass_();

  /// @brief Initialize initial strain of elements
  void initStrain_();

  /// @brief Tangent of the deformed line at the integration points
  /// @details The derivative of the current position (undeformed position plus
  /// displacement) with respect to the line coordinate, using the cached gradients.
  /// @param[out] phiP  3 x ipointCount
  /// @param[in] nodePhi_0  Location of the nodes, 3 x nodeCount
  /// @param[in] nodeU  Translational displacement of nodes, 3 x nodeCount
  /// @param[in] ie  Element index in the rod element group
  void getTangents_(const Matrix &phiP,
                    const Matrix &nodePhi_0,
                    const Matrix &nodeU,
                    const idx_t ie) const;

  /// @brief Xi_K of SVQ Eq. 5.3, the test functions of the internal force (allocation free)
  /// @details f_K = sum_ip w Xi_K r, r = (n, m) (JC Eq. 4.3), with
  ///   Xi_K = [ N'_K I            0      ]
  ///          [ -N_K [phi' x]     N'_K I ]
  /// @param[out] Xi  Xi matrices, 6 x 6 x nodeCount x ipointCount
  /// @param[in] grads  Shape gradients, shapeFuncCount x ipointCount
  /// @param[in] phiP  Tangent phi' of the deformed line at the integration points, 3 x ipointCount
  void getXi_(const Quadix &Xi,
              const Matrix &grads,
              const Matrix &phiP) const;

  /// @brief Xi-tilde_K: Xi_K with the spins interpolated by It_K, the trial functions of the tangent (JC Eq. 4.7)
  /// @details delta(Gamma, K) = diag(Lambda^T, Lambda^T) Xi-tilde_K^T delta q_K with
  ///   Xi-tilde_K = [ N'_K I               0       ]
  ///                [ -It_K^T [phi' x]     It'_K^T ]
  /// @param[out] Xi  Xi matrices, 6 x 6 x nodeCount x ipointCount
  /// @param[in] grads  Shape gradients, shapeFuncCount x ipointCount
  /// @param[in] phiP  Tangent phi' of the deformed line at the integration points, 3 x ipointCount
  /// @param[in] genShapes  generalised shape functions It_K
  /// @param[in] genShapesP  their derivatives It'_K along the line
  void getXiTilde_(const Quadix &Xi,
                   const Matrix &grads,
                   const Matrix &phiP,
                   const Quadix &genShapes,
                   const Quadix &genShapesP) const;

  /// @brief Get the strains in the integration points of an element
  /// @param[out] strains  Strain components at integration points, strain component by integration point
  /// @param[out] w  Integration point weights
  /// @param[in] nodePhi_0  Location of the nodes, 3 x nodeCount
  /// @param[in] nodeU  Translational displacement of nodes, 3 x nodeCount
  /// @param[in] nodeLambda  Rotational orientation of nodes, 3 x 3 x nodeCount
  /// @param[in] ie  Element index
  /// @param[in] spatial  use inertial frame of reference (true) or spatial frame of reference (false)
  void getStrains_(const Matrix &strains,
                   const Vector &w,
                   const Matrix &nodePhi_0,
                   const Matrix &nodeU,
                   const Cubix &nodeLambda,
                   const idx_t ie,
                   const bool spatial = true) const;

  /// @brief Get the rates of the material strains in the integration points of an element, after getStrains_
  /// @param[out] rates  Strain rates, strain component by integration point
  /// @param[in] velo  DOF velocities
  /// @param[in] ie  Element index
  void getStrainRates_(const Matrix &rates, const Vector &velo, const idx_t ie) const;

  /// @brief Get the stresses in the integration points of an element
  /// @param[out] stresses  Stress components at integration points, stress component by integration point
  /// @param[out] w  Integration point weights
  /// @param[in] nodePhi_0  Location of the nodes, 3 x nodeCount
  /// @param[in] nodeU  Translational displacement of nodes, 3 x nodeCount
  /// @param[in] nodeLambda  Rotational orientation of nodes, 3 x 3 x nodeCount
  /// @param[in] ie  Element index
  /// @param[in] spatial  use inertial frame of reference (true) or spatial frame of reference (false)
  /// @param[in] loadCase  Load case identifier
  /// @param[in] velo  DOF velocities; if given, the stresses include the viscous stress of the material
  void getStresses_(const Matrix &stresses,
                    const Vector &w,
                    const Matrix &nodePhi_0,
                    const Matrix &nodeU,
                    const Cubix &nodeLambda,
                    const idx_t ie,
                    const bool spatial = true,
                    const String &loadCase = "",
                    const Vector &velo = Vector()) const;

  /// @brief Store the rod-local node indices of the elements
  void initElemNodes_();

  /// @brief Rebuild the cached dof indices of the nodes of this rod
  void updNodeDofs_() const;

  /// @brief Mark the cached dof indices as outdated (DofSpace changed)
  void invalidateNodeDofs_();

  /// @brief Rotations of all nodes of this rod, to be called before getDisplacments_
  /// @param[in] disp  Displacement vector
  void updNodeRotations_(const Vector &disp) const;

  /// @brief Gather the node positions, displacements and rotations of one element
  /// @details The rotations come from nodeLambda_, so updNodeRotations_ must have run with the same disp
  /// @param[out] nodePhi_0  Node positions, 3 x nodeCount
  /// @param[out] nodeU  Node displacements, 3 x nodeCount
  /// @param[out] nodeLambda  Node rotations, 3 x 3 x nodeCount
  /// @param[in] disp  Displacement vector
  /// @param[in] inodes  Rod-local node indices
  void getDisplacments_(const Matrix &nodePhi_0,
                        const Matrix &nodeU,
                        const Cubix &nodeLambda,
                        const Vector &disp,
                        const IdxVector &inodes) const;

  /// @brief Warn once if the nodes of an element are twisted by more than TWIST_LIMIT against each other
  /// @param[in] globdat  Global data container
  void checkTwist_(const Properties &globdat);

  /// @brief Calculate the potential and dissipated energy of the rod in a single pass
  /// @details The energies are read from the material, which stored them in applyDeform()
  /// @param[out] E_pot  Potential energy value (output)
  /// @param[out] E_diss  Dissipated energy value (output)
  /// @param[out] viscPower  Power lost in the damping (output)
  void getEnergies_(double &E_pot,
                    double &E_diss,
                    double &viscPower) const;

  /// @brief Calculate the strain energy and fill table
  /// @param[out] energy_table  Output energy table
  /// @param[in,out] table_weights  Table weights
  /// @param[in] disp  Displacement vector
  /// @param[in] name  Column name: strainEnergy, or potentialEnergy (to which the contact models add their part)
  void getPotentialEnergy_(XTable &energy_table,
                           const Vector &table_weights,
                           const Vector &disp,
                           const String &name) const;

  /// @brief Calculate dissipated energy and fill table
  /// @param[out] energy_table  Output energy table
  /// @param[in,out] table_weights  Table weights
  /// @param[in] disp  Displacement vector
  void getDissipatedEnergy_(XTable &energy_table,
                            const Vector &table_weights,
                            const Vector &disp) const;

 private:
  Assignable<ElementGroup> rodElems_; ///< Rod element group
  IdxVector rodNodeIdx_;              ///< Rod-local index -> global node index (rodElems_.getNodeIndices(), the topology is constant)
  IdxMatrix elemNodes_;               ///< Rod-local indices of the nodes of every element, nodeCount x rod elements
  Assignable<ElementSet> allElems_;   ///< All elements
  Assignable<NodeSet> allNodes_;      ///< All nodes

  Ref<DofSpace> dofs_;     ///< DOF space
  Ref<Line3D> shapeK_;     ///< Shape functions for stiffness
  Ref<Line3D> shapeM_;     ///< Shape functions for mass
  Ref<Material> material_; ///< Material model
  Ref<Model> hinges_;      ///< Hinge model

  IdxVector transTypes_; ///< Translational DOF types
  IdxVector rotTypes_;   ///< Rotational DOF types
  IdxVector jtypes_;     ///< Joint DOF types

  mutable IdxMatrix nodeDofs_;   ///< Cached dof indices (jtypes_ x rod nodes)
  mutable bool nodeDofsValid_;   ///< False after the DofSpace changed
  mutable Cubix nodeLambda_;     ///< Current node rotations (updNodeRotations_), 3 x 3 x rod nodes

#ifndef NDEBUG
  mutable bool energiesStored_ = false; ///< Debug only: true between applyDeform() and the next assemble_/cancel
#endif

  bool symOnly_;        ///< Symmetric tangent: material part w Xi c Xi^T only
  bool staticRun_;      ///< A tangent was requested: rotations are evaluated in the reduced chart
  Vector rotShift_;     ///< Static runs: total minus reduced rotation vector, per dof (SolverNames::ROT_SHIFT)
  Vector thickFact_;    ///< Thickening factors

  mutable Vector elemTwist_; ///< Largest rotation between the nodes of every element, of the last strain evaluation [rad]
  Array<bool> isTwisted_;    ///< Elements that were above TWIST_LIMIT
  idx_t twistedCount_ = 0;   ///< Their number
  double twistTime_ = 0.;    ///< Time of the first one

  double viscPower_ = 0.;  ///< Power lost in the damping at the last committed state
  double viscEnergy_ = 0.; ///< Energy lost in the damping since the start

  Vector materialYDir_; ///< Material y-direction

  IdxVector givenNodes_; ///< Nodes with given directions
  Matrix givenDirs_;     ///< Given directions for nodes

  Cubix LambdaN_;    ///< Reference rotations per node
  Cubix matStrain0_; ///< Initial strain configuration

  // The reference geometry does not change during a run (as for matStrain0_)
  Matrix nodeCoords_;  ///< Undeformed node positions, 3 x rod nodes
  Cubix elemGrads_;    ///< Reference shape gradients, shapeFuncCount x ipCount x rod elements
  Matrix elemWeights_; ///< Reference integration weights, ipCount x rod elements
  Matrix massWeights_; ///< Reference integration weights of the mass, ipCount x rod elements
  Matrix ipMass_;      ///< Translational mass per length, ipCount x rod elements
  Cubix rotMass_;      ///< Rotational inertia of the nodes in the material frame, 3 x 3 x rod elements

  // Work arrays of getStrains_, getStresses_ and the assembly: created once in
  // initShape_ and overwritten in every call (see the note in utils/helpers.h).
  // Not thread safe. getStrains_ fills ipPhiP_, ipLambda_ and ipLambdaP_ for the current element; the assembly
  // reuses ipPhiP_ and ipLambda_.
  mutable Matrix curPhi_;     ///< Current node locations, 3 x nodeCount
  mutable Matrix ipPhiP_;     ///< Tangents at the integration points, 3 x ipCount
  mutable Cubix ipLambda_;    ///< Rotations at the integration points (Pi = diag(ipLambda_, ipLambda_))
  mutable Cubix ipLambdaP_;   ///< Their gradients
  mutable Matrix lambdaTP_;   ///< Lambda^T Lambda', 3 x 3
  mutable Matrix strainWork_; ///< Material strains, dofCount x ipCount
  mutable Matrix skewPhiP_;   ///< [phi' x] in getXi_ and getXiTilde_, 3 x 3
  mutable MatmulChain<double, 2> matmul_; ///< Matrix products without allocations

  // Work arrays of getElemMass_
  mutable Matrix massLambdaT_; ///< J Lambda^T, 3 x 3
  mutable Matrix nodeRotMass_; ///< Lambda J Lambda^T, 3 x 3
};
