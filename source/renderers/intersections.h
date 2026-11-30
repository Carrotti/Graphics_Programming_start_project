//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef INTERSECTIONS_HEADER
#define INTERSECTIONS_HEADER

//--- Standard Includes ---
#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

//--- Framework Includes ---
#include <primitives.h>
#include <vector3.h>
#include <vector2.h>
#include <scene_manager.h>

namespace gfx
{
	//--- Intersection Tests ---
	[[maybe_unused]]
	bool HitTestSphere(const Sphere& sphere, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record = false, bool reverse_culling = false);

	[[maybe_unused]]
	bool HitTestPlane(const Plane& plane, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record = false, bool reverse_culling = false);

	bool CullTriangle(const Vector3& normal, const Vector3& ray_direction, CullMode cull_mode, bool reverse_culling);

	[[maybe_unused]]
	bool HitTestTriangle(const Triangle& triangle, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record = false, const bool reverse_culling = false);

	[[maybe_unused]]
	bool HitTestTriangleMesh(const TriangleMesh& triangle_mesh, const Ray& ray,
		RayHitRecord& hit_record, const bool ignore_hit_record = false, const bool reverse_culling = false);

	[[maybe_unused]]
	bool HitTestAABB(const AABB& aabb, const Ray& ray);

	bool SceneClosestHitTest(const Scene* scene, const Ray& ray, RayHitRecord& closest_hit, bool ignore_record = false, bool reverse_culling = false);
}
#endif //INTERSECTIONS_HEADER