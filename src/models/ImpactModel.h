/**
 * @file ImpactModel.h
 * @author Til Gärtner
 * @brief Rigid bodies that hit a lattice
 */

#pragma once

#include <jem/base/Class.h>

#include <jem/base/System.h>
#include <jem/util/Properties.h>
#include <jive/Array.h>
#include <jive/fem/NodeGroup.h>
#include <jive/fem/NodeSet.h>
#include <jive/fem/XNodeSet.h>
#include <jive/model/Actions.h>
#include <jive/model/Model.h>
#include <jive/model/ModelFactory.h>
#include <jive/util/Assignable.h>
#include <jive/util/Constraints.h>
#include <jive/util/DofSpace.h>
#include <jive/util/Globdat.h>
#include <jive/util/XDofSpace.h>

using jem::idx_t;
using jem::newInstance;
using jive::IdxVector;
using jive::Properties;
using jive::Ref;
using jive::String;
using jive::StringVector;
using jive::Vector;
using jive::fem::NodeGroup;
using jive::fem::NodeSet;
using jive::model::Actions;
using jive::model::Model;
using jive::util::Assignable;
using jive::util::Constraints;
using jive::util::DofSpace;
using jive::util::Globdat;
using jive::util::XDofSpace;

/// @brief Rigid bodies that hit a lattice
/// @details A body is one node with a mass and an initial velocity, which only moves along one displacement dof. Its name
/// is a node group, e.g. for GroupOutput. Nodes of the lattice can be tied to it. A body with a penalty is a plate of a
/// PlateContactModel that this model creates, and touches the rods or another body.
/// This model stands after the lattice in the model list.
///
/// Deprecated: without bodies, node groups get the acceleration - force / weight, with the force of the previous step.
class ImpactModel : public Model
{
 public:
  JEM_DECLARE_CLASS(ImpactModel, Model);

  /// @name Property identifiers
  /// @{
  static const char *TYPE_NAME;    ///< Model type name
  static const char *NODES_PROP;   ///< Node groups property
  static const char *DOF_PROP;     ///< DOF types property
  static const char *WEIGHTS_PROP; ///< Impactor weights property

  static const char *BODIES_PROP;   ///< Names of the rigid bodies
  static const char *BODY_DOF_PROP; ///< Displacement dof along which all bodies move
  static const char *MASS_PROP;     ///< Mass of a body
  static const char *VELOCITY_PROP; ///< Initial velocity of a body (default 0)
  static const char *POSITION_PROP; ///< Initial coordinate of its surface (default: that of the nodes tied to it or touched)
  /// @}

  /// @brief Constructor with configuration and properties
  /// @param[in] name  Model name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  explicit ImpactModel

      (const String &name,
       const Properties &conf,
       const Properties &props,
       const Properties &globdat);

  /// @brief Handle model actions for impact boundary conditions
  /// @param[in] action  Action name to execute
  /// @param[in] params  Action parameters
  /// @param[in] globdat  Global data container
  /// @return true if action was handled
  virtual bool takeAction

      (const String &action,
       const Properties &params,
       const Properties &globdat) override;

  /// @brief Factory method for creating new ImpactModel instances
  /// @param[in] name  Model name
  /// @param[out] conf  Actually used configuration properties (output)
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  /// @return Reference to new ImpactModel instance
  static Ref<Model> makeNew

      (const String &name,
       const Properties &conf,
       const Properties &props,
       const Properties &globdat);

  /// @brief Register ImpactModel type with ModelFactory
  static void declare();

 private:
  /// @brief A rigid body
  struct Body
  {
    String name;      ///< Also its node group
    idx_t inode;      ///< Its node
    double mass;      ///< Mass
    double velocity;  ///< Initial velocity
    IdxVector tied;   ///< Nodes tied to it
  };

  /// @brief Read the bodies from the input, create their nodes and the contact model
  /// @param[out] conf  Actually used configuration properties
  /// @param[in] props  User-specified model properties
  /// @param[in] globdat  Global data container
  void initBodies_(const Properties &conf,
                   const Properties &props,
                   const Properties &globdat);

  /// @brief Hold the bodies in all dofs but one and link the nodes tied to them
  void holdBodies_() const;

  /// @brief Apply the acceleration - force / weight (deprecated input)
  /// @param[in] globdat  Global data container
  void applyWeights_(const Properties &globdat) const;

  /// @name System components
  /// @{
  Ref<DofSpace> dofs_;        ///< Degree of freedom space
  Ref<Constraints> cons_;     ///< Constraint manager
  Assignable<NodeSet> nodes_; ///< Node set
  /// @}

  /// @name Impact configuration
  /// @{
  StringVector nodeGroups_; ///< Node group names
  StringVector dofNames_;   ///< DOF type names
  Vector weights_;          ///< Impactor weights for each group/DOF
  jem::Array<Body> bodies_; ///< Rigid bodies
  idx_t axis_;              ///< Dof type along which they move
  Ref<Model> contact_;      ///< Contact of the bodies, may be NIL
  /// @}
};
