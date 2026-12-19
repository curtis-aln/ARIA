#pragma once

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <vector>
#include "connection.h"
#include "../../Utils/Graphics/cell_look/cell_look.h"

/*
Renders the connections between cells as capsules: a quad strip along each connection plus two end caps, all sampled
from one radial brush texture (CellProfile::TendonSoft or TendonSolid). The centre column of the brush is the
cross-section and is stretched along the length; the left and right halves are the rounded ends. Thickness follows the
stretch of the connection, the colour comes from the connection.

CellLookSettings::soft_tendons picks the glowing additive profile or the solid alpha-blended one.
*/

struct ConnectionSettings
{
	inline static float min_thickness = 70.f;
	inline static float max_thickness = 100.f;

	// worst-case connection count, used to pre-warm the vertex array
	inline static size_t max_connections_hint = 3000;
};


class ConnectionRenderer
{
	// stations along a connection: cap tip, cell A, fade end, fade start, cell B, cap tip
	static constexpr size_t k_stations = 6;
	static constexpr size_t k_verts_per_connection = (k_stations - 1) * 6;

	sf::VertexArray verts_{ sf::PrimitiveType::Triangles };
	sf::Texture soft_texture_{};
	sf::Texture solid_texture_{};
	bool soft_ = false;   // what the vertices were last built as, so draw() picks the matching texture and blend

public:
	// Needs a live GL context. Call once after the window exists.
	[[nodiscard]] bool init()
	{
		// pre-warm so the first frames don't reallocate; resize(0) keeps the capacity
		verts_.resize(ConnectionSettings::max_connections_hint * k_verts_per_connection);
		verts_.resize(0);

		bool ok = build_cell_profile_texture(CellProfile::TendonSoft, soft_texture_);
		ok = build_cell_profile_texture(CellProfile::TendonSolid, solid_texture_) && ok;
		return ok;
	}

	// Call once per frame, before drawing, with the latest connection list.
	void update(const std::vector<Connection>& connections)
	{
		soft_ = CellLookSettings::soft_tendons;
		verts_.resize(connections.size() * k_verts_per_connection);

		size_t vertex_index = 0;
		for (const Connection& conn : connections)
			build_capsule(conn, vertex_index);

		verts_.resize(vertex_index);   // degenerate connections write nothing
	}

	void draw(sf::RenderTarget& target) const
	{
		if (verts_.getVertexCount() == 0)
			return;

		const CellProfile profile = soft_ ? CellProfile::TendonSoft : CellProfile::TendonSolid;

		sf::RenderStates states;
		states.blendMode = cell_profile_blend(profile);
		states.texture = soft_ ? &soft_texture_ : &solid_texture_;
		target.draw(verts_, states);
	}

private:
	static float distance_ratio(const float dist, const float min_dist, const float max_dist)
	{
		const float range = max_dist - min_dist;
		if (range <= 0.f)
			return 0.f;

		return std::clamp((dist - min_dist) / range, 0.f, 1.f);
	}

	static std::uint8_t to_byte(const float v) { return static_cast<std::uint8_t>(std::clamp(v + 0.5f, 0.f, 255.f)); }

	void build_capsule(const Connection& conn, size_t& vertex_index)
	{
		const sf::Vector2f diff = conn.pos_b - conn.pos_a;
		const float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y);
		if (dist < 0.0001f)
			return;

		const sf::Vector2f dir = diff / dist;
		const sf::Vector2f normal{ -dir.y, dir.x };

		const float stretch = distance_ratio(dist, conn.min_dist, conn.max_dist);
		const float half = 0.5f * (ConnectionSettings::min_thickness +
			(ConnectionSettings::max_thickness - ConnectionSettings::min_thickness) * (1.f - stretch));
		const float fade = std::max(0.f, std::min(dist * 0.5f, conn.min_dist * 0.25f));

		const float tex = static_cast<float>((soft_ ? soft_texture_ : solid_texture_).getSize().x);
		const float mid = tex * 0.5f;

		// the brush's left half is the A cap, its centre column is the body, its right half is the B cap
		const float along[k_stations] = { -half, 0.f, fade, dist - fade, dist, dist + half };
		const float tex_u[k_stations] = { 0.f, mid, mid, mid, mid, tex };

		const float end_k = soft_ ? 1.f - CellLookSettings::tendon_end_fade : 1.f;
		const float weight[k_stations] = { end_k, end_k, 1.f, 1.f, end_k, end_k };
		const float peak = static_cast<float>(conn.col.a) * (soft_ ? CellLookSettings::tendon_glow : 1.f);

		sf::Vertex grid[k_stations][2];
		for (size_t i = 0; i < k_stations; ++i)
		{
			const sf::Vector2f centre = conn.pos_a + dir * along[i];
			const sf::Color col{ conn.col.r, conn.col.g, conn.col.b, to_byte(peak * weight[i]) };

			grid[i][0] = { .position = centre + normal * half, .color = col, .texCoords = { tex_u[i], 0.f } };
			grid[i][1] = { .position = centre - normal * half, .color = col, .texCoords = { tex_u[i], tex } };
		}

		for (size_t i = 0; i + 1 < k_stations; ++i)
		{
			verts_[vertex_index++] = grid[i][0];
			verts_[vertex_index++] = grid[i][1];
			verts_[vertex_index++] = grid[i + 1][1];
			verts_[vertex_index++] = grid[i][0];
			verts_[vertex_index++] = grid[i + 1][1];
			verts_[vertex_index++] = grid[i + 1][0];
		}
	}
};