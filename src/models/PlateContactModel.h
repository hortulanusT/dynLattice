/**
 * @file PlateContactModel.h
 * @author Til Gärtner
 * @brief Contact of rod nodes with rigid flat plates
 */

#pragma once

#include <jem/base/Array.h>
#include <jem/base/Class.h>
#include <jem/util/Properties.h>
#include <jive/Array.h>
#include <jive/algebra/MatrixBuilder.h>
#include <jive/fem/NodeSet.h>
#include <jive/model/Model.h>
#include <jive/util/Assignable.h>
#include <jive/util/Constraints.h>
#include <jive/util/DofSpace.h>

using jem::Array;
using jem::idx_t;
using jem::Ref;
using jive::IdxVector;
using jive::Properties;
using jive::String;
using jive::Vector;
using jive::algebra::MatrixBuilder;
using jive::fem::NodeSet;
using jive::model::Model;
using jive::util::Assignable;
using jive::util::Constraints;
using jive::util::DofSpace;

/// @brief Penalty contact of the rod nodes with rigid flat plates
/// @details A plate is an unbounded plane normal to a displacement dof. It follows the mean position of a node group.
/// A rod node closer to the surface than the contact radius r gets the force k (r - d) along the normal, without
/// friction. The nodes of the group share the opposite force, so it is part of their response. Checking the nodes is
/// enough: a straight element between two nodes on one side of a plane does not cross it.
///
/// The model stands beside the lattice in the model list, after it: a plate acts on all rods of its element group,
/// whichever lattice they belong to. LatticeModel resets the energy variables that this model adds to.
class PlateContactModel : public Model
{
 public:
  JEM_DECLARE_CLASS(PlateContactModel, Model);

  /// @name Property identifiers
  /// @{
  static const char *TYPE_NAME;    ///< Model type name
  static const char *PLATES_PROP;  ///< Node groups that are plates
  static const char *RODS_PROP;    ///< Element group of the rods (default: beams)
  static const char *RADIUS_PROP;  ///< Contact radius of the rods
  static const char *DOF_PROP;     ///< Direction normal to a plate
  static const char *OFFSET_PROP;  ///< Distance of a plate surface beyond its nodes
  static const char *PENALTY_PROP; ///< Penalty stiffness of a plate
  /// @}

  /// @brief Constructor
  /// @param[in] name  Model name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  explicit PlateContactModel(const String &name,
                             const Properties &conf,
                             const Properties &props,
                             const Properties &globdat);

  /// @brief Handle model actions
  /// @param[in] action  Action name to execute
  /// @param[in] params  Action parameters
  /// @param[in] globdat  Global data container
  /// @return true if action was handled
  virtual bool takeAction(const String &action,
                          const Properties &params,
                          const Properties &globdat) override;

  /// @brief Create new PlateContactModel instance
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

 protected:
  /// @brief A plate and the nodes it can touch
  struct Plate
  {
    String name;        ///< Node group
    idx_t axis;         ///< Dof type of the normal, also the space direction
    double side;        ///< +1 if the lattice is at larger coordinates than the plate, else -1
    double surface;     ///< Initial coordinate of the surface along the axis
    double penalty;     ///< Penalty stiffness
    IdxVector group;    ///< Nodes of the plate
    IdxVector nodes;    ///< All other rod nodes, checked against the plate
    Vector nodeCoords;  ///< Their initial coordinates along the axis
    IdxVector dofs;     ///< Dofs of the plate nodes along the axis (see updDofs_)
    IdxVector nodeDofs; ///< Dofs of the checked nodes along the axis (see updDofs_)
    bool warned;        ///< Whether a free plate was reported
  };

  /// @brief Read one plate from the input and collect its nodes
  /// @param[out] plate  The plate, its name is given
  /// @param[out] conf  Actually used configuration of the plate
  /// @param[in] props  User-specified properties of the plate
  /// @param[in] isRodNode  1 for every node of a rod, else 0 (all nodes)
  /// @param[in] globdat  Global data container
  void initPlate_(Plate &plate,
                  const Properties &conf,
                  const Properties &props,
                  const IdxVector &isRodNode,
                  const Properties &globdat) const;

  /// @brief Compute the contact with all plates and store its energy and stiffness (energy_, nodeEnergy_, dofStiff_)
  /// @param[in,out] mbld  Stiffness matrix builder, updated with the contact stiffness (may be NIL)
  /// @param[in,out] fint  Internal force vector, updated with the contact forces
  /// @param[in] disp  Displacement vector
  void computeContacts_(const Ref<MatrixBuilder> &mbld,
                        const Vector &fint,
                        const Vector &disp);

  /// @brief Fill the cached dof indices of the plates
  void updDofs_();

  /// @brief Mark the cached dof indices as outdated (connected to the DofSpace events)
  void invalidateDofs_();

 private:
  Assignable<NodeSet> allNodes_; ///< All nodes in the model
  Ref<DofSpace> dofs_;           ///< DOF space
  Ref<Constraints> cons_;        ///< Constraints, to see whether a plate is held
  Array<Plate> plates_;          ///< The plates
  double radius_;                ///< Contact radius of the rods
  bool dofsValid_;               ///< False after the DofSpace changed

  double energy_;     ///< Penalty energy of the last force evaluation (the committed state at COMMIT)
  Vector nodeEnergy_; ///< The same per node
  Vector dofStiff_;   ///< Contact stiffness per dof of the last force evaluation, for the time step
};
