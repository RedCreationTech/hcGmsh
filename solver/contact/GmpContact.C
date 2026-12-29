// Optional hc_moose/MOOSE extension. The stock friction callback is passed
// (pressure, slip rate, 0) without a node or a previous solution.
#include "ComputeFrictionalForceLMMechanicalContact.h"
#include "MooseParsedFunction.h"
#include "MooseVariableFE.h"
#include "SystemBase.h"
#include "Registry.h"
#include "MeshGenerator.h"
#include "MooseMeshUtils.h"
#include "libmesh/boundary_info.h"
#include "libmesh/mesh_base.h"
#include <set>
#include <algorithm>
#include <map>

// Preserve the named surfaces used by loads and history requests. Each rank
// copies memberships on its own elements and resident ghosts. No centroid or
// neighbor test is needed, including when a surface crosses a partition.
class GmpContactUnion : public MeshGenerator
{
public:
  static InputParameters validParams()
  {
    auto p = MeshGenerator::validParams();
    p.addRequiredParam<MeshGeneratorName>("input", "Mesh containing the contact surfaces");
    p.addRequiredParam<std::vector<BoundaryName>>("included_boundaries", "Source sidesets");
    p.addRequiredParam<BoundaryName>("new_sideset_name", "Combined contact surface");
    return p;
  }

  GmpContactUnion(const InputParameters & p) : MeshGenerator(p), _input(getMesh("input")) {}

  std::unique_ptr<MeshBase> generate() override
  {
    auto mesh = std::move(_input);
    auto & info = mesh->get_boundary_info();
    const auto & sources = getParam<std::vector<BoundaryName>>("included_boundaries");
    const auto & name = getParam<BoundaryName>("new_sideset_name");
    if (sources.size() < 2 || MooseMeshUtils::getBoundaryID(name, *mesh) != Moose::INVALID_BOUNDARY_ID)
      paramError("new_sideset_name", "Expected multiple sidesets and an unused target name");
    const auto ids = MooseMeshUtils::getBoundaryIDs(*mesh, sources, false);
    const auto target = MooseMeshUtils::getBoundaryIDs(*mesh, {name}, true).at(0);
    std::set<boundary_id_type> found;
    std::set<std::pair<dof_id_type, unsigned short>> faces;
    for (const auto & [element, side, id] : info.build_side_list())
      if (std::find(ids.begin(), ids.end(), id) != ids.end())
      {
        faces.emplace(element, side);
        found.insert(id);
      }
    mesh->comm().set_union(found);
    if (found.size() != sources.size() || found.count(target))
      paramError("included_boundaries", "Missing, empty or duplicate contact surfaces");
    for (const auto & [element, side] : faces)
      info.add_side(mesh->elem_ptr(element), side, target);
    info.sideset_name(target) = name;
    mesh->unset_is_prepared();
    return mesh;
  }

private:
  std::unique_ptr<MeshBase> & _input;
};

registerMooseObject("GmpContactApp", GmpContactUnion);

class GmpStepFriction : public MooseParsedFunction
{
public:
  using MooseParsedFunction::MooseParsedFunction;
  using MooseParsedFunction::value;

  // Each MOOSE thread has its own Function. The constraint binds z immediately
  // before the base implementation evaluates the friction law for this DOF.
  void setPreviousPressure(Real p) const { _previous = p; }

  ADReal value(const ADReal & t, const ADPoint & p) const override
  {
    ADPoint args(p);
    args(2) = ADReal(_previous);
    return Function::value(t, args);
  }

private:
  mutable Real _previous = 0.;
};

class GmpStepContact : public ComputeFrictionalForceLMMechanicalContact
{
public:
  static InputParameters validParams()
  {
    auto p = ComputeFrictionalForceLMMechanicalContact::validParams();
    p.addRequiredParam<std::vector<Real>>("pressure_snapshots",
                                         "Converged times at which to remember nodal pressure");
    return p;
  }

  GmpStepContact(const InputParameters & p)
    : ComputeFrictionalForceLMMechanicalContact(p),
      _law(dynamic_cast<const GmpStepFriction *>(_function_friction)),
      _starts(getParam<std::vector<Real>>("pressure_snapshots")),
      _saved(declareRestartableData<Snapshots>("gmp_step_pressures"))
  {
    if (!_law || !_3d)
      paramError("function_friction", "GmpStepContact requires GmpStepFriction and 3D contact");
    if (_starts.empty() || !std::is_sorted(_starts.begin(), _starts.end()) ||
        _starts.front() <= 0.)
      paramError("pressure_snapshots", "Expected sorted positive step boundaries");
  }

protected:
  void enforceConstraintOnDof3d(const DofObject * const dof) override
  {
    const auto after = std::upper_bound(_starts.begin(), _starts.end(), _t_old);
    Real pressure = 0.;
    if (after != _starts.begin())
    {
      const auto start = *std::prev(after);
      auto & saved = _saved[dof->id()];
      if (saved.first != start)
      {
        // Never substitute a trial pressure or an intervening increment.
        if (_t_old != start)
          mooseError("Missing converged pressure at time ", start, " for contact node ", dof->id());
        const auto index = dof->dof_number(_sys.number(), _var->number(), 0);
        saved = {start, _sys.solutionOld()(index)};
      }
      pressure = saved.second;
    }
    _law->setPreviousPressure(pressure);
    ComputeFrictionalForceLMMechanicalContact::enforceConstraintOnDof3d(dof);
  }

  using Snapshots = std::map<dof_id_type, std::pair<Real, Real>>;
  const GmpStepFriction * const _law;
  const std::vector<Real> & _starts;
  Snapshots & _saved;
};

registerMooseObject("GmpContactApp", GmpStepFriction);
registerMooseObject("GmpContactApp", GmpStepContact);

extern "C" void GmpContactApp__registerAll(Factory & f, ActionFactory &, Syntax &)
{
  Registry::registerObjectsTo(f, {"GmpContactApp"});
}
