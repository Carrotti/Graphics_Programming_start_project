#include "software_path_tracer.h"
#include "intersections.h"

using namespace gfx;


// Returns true when the hit point lies within half_width (local space) of
// any triangle edge. Works for Triangle and TriangleMesh primitives.
bool SoftwarePathTracer::IsOnTriangleEdge(const Scene* scene, const SceneObject& object,
	const RayHitRecord& hit, const float half_width)
{
	if (!hit.barycentric_coordinates.has_value()) return false;

	const Primitive* prim{ scene->primitives_factory.Get(object.primitive_index) };
	Vector3 p0{}, p1{}, p2{};
	if (prim->type == PrimitiveType::kTriangleMesh && hit.vertex_indices.has_value())
	{
		const TriangleMesh* mesh{ static_cast<const TriangleMesh*>(prim) };
		const auto& idx{ hit.vertex_indices.value() };
		p0 = mesh->vertices[idx[0]].position;
		p1 = mesh->vertices[idx[1]].position;
		p2 = mesh->vertices[idx[2]].position;
	}
	else if (prim->type == PrimitiveType::kTriangle)
	{
		const Triangle* tri{ static_cast<const Triangle*>(prim) };
		p0 = tri->v0; p1 = tri->v1; p2 = tri->v2;
	}
	else
		return false; // Spheres/planes have no edges.

	const float u{ hit.barycentric_coordinates.value().x }; // weight of v1
	const float v{ hit.barycentric_coordinates.value().y }; // weight of v2
	const float w{ 1.f - u - v };                           // weight of v0

	// Distance from the hit point to the edge opposite a vertex is
	// (barycentric weight) * (triangle height over that edge),
	// and height = 2 * area / edge_length.
	const float two_area{ Vector3::Cross(p1 - p0, p2 - p0).Magnitude() };
	const float len_12{ (p2 - p1).Magnitude() }; // opposite v0
	const float len_20{ (p0 - p2).Magnitude() }; // opposite v1
	const float len_01{ (p1 - p0).Magnitude() }; // opposite v2
	if (len_12 <= 0.f || len_20 <= 0.f || len_01 <= 0.f) return false;

	const float d0{ w * two_area / len_12 };
	const float d1{ u * two_area / len_20 };
	const float d2{ v * two_area / len_01 };
	return std::min({ d0, d1, d2 }) < half_width;
}


// Unclipped slab test: entry and exit parameters of the ray through the box.
bool SoftwarePathTracer::RayBoxInterval(const AABB& box, const Ray& ray, float& t_enter, float& t_exit)
{
	t_enter = std::numeric_limits<float>::lowest();
	t_exit = std::numeric_limits<float>::max();
	for (uint8_t a = 0; a < 3; ++a)
	{
		if (ray.direction[a] == 0.f)
		{
			if (ray.origin[a] < box.min[a] || ray.origin[a] > box.max[a]) return false;
			continue;
		}
		const float inv{ 1.f / ray.direction[a] };
		float t0{ (box.min[a] - ray.origin[a]) * inv };
		float t1{ (box.max[a] - ray.origin[a]) * inv };
		if (t0 > t1) std::swap(t0, t1);
		t_enter = std::max(t_enter, t0);
		t_exit = std::min(t_exit, t1);
		if (t_enter > t_exit) return false;
	}
	return t_exit > 0.f;
}

// A point on the box surface is on an edge when it is within h of the
// face planes on at least two axes.
bool SoftwarePathTracer::IsBoxEdge(const AABB& box, const Vector3& p, const float h)
{
	int near_faces{ 0 };
	for (uint8_t a = 0; a < 3; ++a)
	{
		if (std::abs(p[a] - box.min[a]) < h || std::abs(p[a] - box.max[a]) < h)
			++near_faces;
	}
	return near_faces >= 2;
}

// Tests the front and back crossing of the box; only crossings in front of
// max_t (the current nearest hit) count. Ray is in the box's own space.
bool SoftwarePathTracer::BoxEdgeHit(const AABB& box, const Ray& local_ray, const float max_t,
	const float footprint_per_t, float& hit_t)
{
	if (!box.IsValid()) return false;
	float t_enter{}, t_exit{};
	if (!RayBoxInterval(box, local_ray, t_enter, t_exit)) return false;

	// The ray param t is shared between spaces; the local direction length
	// converts the world-space pixel footprint to local space.
	const float dir_len{ local_ray.direction.Magnitude() };
	for (const float t : { t_enter, t_exit })
	{
		if (t < local_ray.min || t >= max_t) continue;
		const Vector3 p{ local_ray.origin + local_ray.direction * t };
		const float h{ 0.5f * kBoxLineWidthPx * footprint_per_t * t * dir_len };
		if (IsBoxEdge(box, p, h))
		{
			hit_t = t;
			return true;
		}
	}
	return false;
}

ColorRgba SoftwarePathTracer::BvhDepthColor(const uint32_t depth)
{
	static const std::array<ColorRgba, 6> palette{
		ColorRgba(1.f, 0.2f, 0.2f), ColorRgba(1.f, 0.6f, 0.1f),
		ColorRgba(0.9f, 0.9f, 0.1f), ColorRgba(0.2f, 0.9f, 0.3f),
		ColorRgba(0.2f, 0.7f, 1.f), ColorRgba(0.8f, 0.3f, 1.f) };
	return palette[depth % palette.size()];
}

// return true if ray hit bounding box in front of scene_t, and set out_color to the overlay color
bool SoftwarePathTracer::BoundingBoxOverlay(const Scene* scene, const Ray& view_ray, const float scene_t,
	const float footprint_per_t, const BoundingBoxMode mode, ColorRgba& out_color)
{
	float best_t{ scene_t };
	bool found{ false };

	for (const SceneObject& object : scene->objects)
	{
		const Primitive* prim{ scene->primitives_factory.Get(object.primitive_index) };
		if (!prim || !prim->bounding_box.has_value()) continue;

		const Ray local_ray{ object.instance_transformation.has_value() ?
			object.instance_transformation->TransformRay(view_ray) : view_ray };

		float t{};
		if (BoxEdgeHit(prim->bounding_box.value(), local_ray, best_t, footprint_per_t, t))
		{
			best_t = t;
			out_color = ColorRgba(1.f, 0.85f, 0.1f);
			found = true;
		}

		if (mode == BoundingBoxMode::kObjects || prim->type != PrimitiveType::kTriangleMesh)
			continue;
		const TriangleMesh* mesh{ static_cast<const TriangleMesh*>(prim) };
		if (!mesh->bvh_data) continue;

		std::array<std::pair<uint32_t, uint32_t>, 64> stack{};
		int sp{ 0 };
		stack[sp++] = { 0u, 0u };
		while (sp > 0)
		{
			const auto [node_idx, depth] = stack[--sp];
			const tinybvh::BVH& bvh{ mesh->bvh_data->bvh.bvh4.bvh }; // this is a weird line
			const tinybvh::BVH::BVHNode& bvh_node{ bvh.bvhNode[node_idx] };
			const AABB bounds(
				{ bvh_node.aabbMin.x, bvh_node.aabbMin.y, bvh_node.aabbMin.z },
				{ bvh_node.aabbMax.x, bvh_node.aabbMax.y, bvh_node.aabbMax.z }
			);
			
			Ray cull_ray{ local_ray };
			cull_ray.max = best_t;
			if (!HitTestAABB(bounds, cull_ray)) continue;

			const bool leaf{ bvh_node.isLeaf() };
			if (leaf || mode == BoundingBoxMode::kBvhAll)
			{
				if (BoxEdgeHit(bounds, local_ray, best_t, footprint_per_t, t))
				{
					best_t = t;
					out_color = leaf ? ColorRgba(0.1f, 0.9f, 1.f) : BvhDepthColor(depth);
					found = true;
				}
			}
			if (!leaf && sp + 2 <= static_cast<int>(stack.size()))
			{
				stack[sp++] = { bvh_node.leftFirst, depth + 1 };
				stack[sp++] = { bvh_node.leftFirst + 1, depth + 1 };
			}
		}
	}
	return found;
}


ColorRgba SoftwarePathTracer::RenderDebugViews(const Ray& view_ray, const FrameData& frame_data, uint32_t& hash_state)
{
	RayHitRecord closest_hit_record{};
	const bool did_hit{ SceneClosestHitTest(frame_data.scene, view_ray, closest_hit_record) };
	if (context_->debug_params.bounding_box_mode != BoundingBoxMode::kOff)
	{
		const float footprint_per_t{ 2.f * frame_data.FOV / static_cast<float>(frame_data.height) };
		ColorRgba overlay_color{};
		if (BoundingBoxOverlay(frame_data.scene, view_ray, closest_hit_record.t, footprint_per_t,
			context_->debug_params.bounding_box_mode, overlay_color))
			return ColorRgba(overlay_color);
	}
	if (!did_hit)
		return frame_data.scene->background_color;



	ShadingInput shading_input{ ConstructShadingInput(closest_hit_record) };
	const SceneObject& obj{ frame_data.scene->objects.at(closest_hit_record.object_index) };
	const Material* material{ frame_data.scene->materials_factory.Get(obj.material_index) };
	const SurfaceProperties surface{ material->GetSurfaceProperties(shading_input, frame_data.scene->textures_factory) };
	shading_input.world_normal = surface.shading_normal;

	switch (context_->debug_params.visualization_mode)
	{
	case VisualizationMode::kNormals:
	{
		const Vector3& n = shading_input.world_normal;
		return ColorRgba(
			(n.x + 1.f) * 0.5f,
			(n.y + 1.f) * 0.5f,
			(n.z + 1.f) * 0.5f);
	}
	case VisualizationMode::kAlbedo:
		return ColorRgba(surface.albedo);
	case VisualizationMode::kDepth:
	{
		const float max_depth{ 100.f };
		const float scaled_t{ 1.f - std::clamp(closest_hit_record.t / max_depth, 0.f, 1.f) };
		return ColorRgba(scaled_t);
	}
	case VisualizationMode::kUV:
		if (!shading_input.texture_coordinates.has_value())
			return ColorRgba::Black();
		return ColorRgba(
			shading_input.texture_coordinates.value().x,
			shading_input.texture_coordinates.value().y,
			0);
	case VisualizationMode::kMetallicRoughness:
		return ColorRgba(0.f, surface.roughness, surface.metallic);
	case VisualizationMode::kDirectOnly:
		return DirectIllumination(shading_input, surface, material, frame_data.scene, hash_state);
	case VisualizationMode::kF0:
		return ColorRgba(surface.f0);
	case VisualizationMode::kAttenuationColor:
		return ColorRgba(surface.attenuation_color);
	case VisualizationMode::kReflectance:
		return ColorRgba(surface.reflectance);
	case VisualizationMode::kTransmission:
		return ColorRgba(surface.transmission);
	case VisualizationMode::kIor:
	{
		const float max{ 3.f }, min{ 1.f };
		return  ColorRgba((surface.ior - min) / (max - min));
	}
	case VisualizationMode::kOcclusion:
		return ColorRgba(surface.occlusion);
	case VisualizationMode::kAttenuationDistance:
		return ColorRgba(surface.attenuation_distance);
	case VisualizationMode::kThickness:
		return ColorRgba(surface.thickness);
	case VisualizationMode::kAlphaParams:
		if (surface.alpha_params.mode == AlphaMode::kMask)
			return ColorRgba(surface.alpha_params.cutoff, 0, 0);
		else if (surface.alpha_params.mode == AlphaMode::kBlend)
			return ColorRgba(0, surface.alpha_params.cutoff, 0);
		else
			return ColorRgba(0, 0, surface.alpha_params.cutoff);
	case VisualizationMode::kWireframe:
	{
		// World-space size of one pixel at the hit distance.
		const float pixel_footprint{ 1.f * frame_data.FOV * closest_hit_record.t
			/ static_cast<float>(frame_data.height) };
		// hit.ray is in object space; its direction length encodes the
		// instance scale, so this converts the footprint to local space.
		const float local_footprint{ pixel_footprint
			* closest_hit_record.ray.direction.Magnitude() };
		const float half_width{ 0.5f * kWireframeLineWidthPx * local_footprint };

		if (IsOnTriangleEdge(frame_data.scene, obj, closest_hit_record, half_width))
			return ColorRgba(0.f, 1.f, 0.4f);
		else
		{
			// Dim facing-ratio fill so the silhouette/shape stays readable.
			const float facing{ std::abs(Vector3::Dot(
				shading_input.world_normal, shading_input.view_direction)) };
			return ColorRgba(0.05f + 0.15f * facing);
		}
	}
	default:
		std::cerr << "Unhandled visualization mode: "
			<< static_cast<int>(context_->debug_params.visualization_mode) << std::endl;
		return ColorRgba::Black();
	}
}