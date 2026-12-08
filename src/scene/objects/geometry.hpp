#ifndef _HPP_OBJECT_GEOMETRY
#define _HPP_OBJECT_GEOMETRY

#include "base/math/vector3.hpp"
#include "defines.hpp"
#include "scene/object.hpp"
#include "scene/resources/geometrydata.hpp"
#include "types/interpreter.hpp"
#include "types/resource.hpp"

namespace blunted {

class Geometry : public Object {
public:
  Geometry(const std::string& name, e_ObjectType objectType = e_ObjectType_Geometry);
  Geometry(const Geometry& src, const std::string& postfix);
  virtual ~Geometry();

  virtual void Exit();

  void SetGeometryData(boost::intrusive_ptr<Resource<GeometryData>> geometryData);
  boost::intrusive_ptr<Resource<GeometryData>> GetGeometryData();

  virtual void OnUpdateGeometryData(bool updateMaterials = true);

  virtual void Poke(e_SystemType targetSystemType);

  virtual void RecursiveUpdateSpatialData(e_SpatialDataType spatialDataType,
                                          e_SystemType excludeSystem = e_SystemType_None);

  virtual AABB GetAABB() const;

  virtual void ApplyForceAtRelativePosition(float force, const Vector3& direction,
                                            const Vector3& position);

  // Per-object render opacity in [0,1]. 1 (the default) uses the normal opaque
  // deferred path and is byte-for-byte identical to the pre-feature behaviour;
  // values below 1 route the object to a separate forward alpha-blended pass
  // (see GraphicsCamera / Renderer3DMessage_RenderView). This is plain per-
  // instance state on the scene object, so it never mutates shared textures or
  // materials. Written from the game thread, read from the graphics thread when
  // the view is enqueued (a single float, so a one-frame lag is the worst case).
  void SetOpacity(float opacity) { this->opacity = opacity; }
  float GetOpacity() const { return opacity; }

protected:
  boost::intrusive_ptr<Resource<GeometryData>> geometryData;
  float opacity = 1.0f;
};

class IGeometryInterpreter : public Interpreter {
public:
  virtual void OnLoad(boost::intrusive_ptr<Geometry> geom) = 0;
  virtual void OnUpdateGeometry(boost::intrusive_ptr<Geometry> geometry, bool updateMaterials) = 0;
  virtual void OnUnload() = 0;
  virtual void OnMove(const Vector3& position) = 0;
  virtual void OnRotate(const Quaternion& rotation) = 0;

  virtual void OnPoke() = 0;

  virtual void ApplyForceAtRelativePosition(float, const Vector3&, const Vector3&){};

protected:
};

}  // namespace blunted

#endif
