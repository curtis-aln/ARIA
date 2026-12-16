#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <vector>

#include "soft_body_settings.h"

// Per-cell jelly state, keyed by cell id (slots are reused after death, see the age check). Render thread only.
class SoftBodySolver
{
	struct CellVisual
	{
		float qx = 0.f, qy = 0.f;     // interior lag, in radii
		float vx = 0.f, vy = 0.f;     // its velocity
		sf::Vector2f prev_vel{};
		uint32_t last_seen = 0;
		uint32_t last_age = 0;
		bool live = false;
	};

	std::vector<uint32_t> cand_{}, cell_of_{}, grid_start_{}, grid_cursor_{}, grid_items_{};

	static constexpr uint32_t k_max_id = 1u << 24;   // ids above this (or UINT32_MAX = no id) get no jelly

	using clock = std::chrono::steady_clock;
	clock::time_point last_time_ = clock::now();
	std::vector<CellVisual> state_{};
	uint32_t frame_ = 0;
	uint64_t last_iter_ = 0;

	static void clamp_eigen(SoftDeform& d, const float lo, const float hi)
	{
		const float m = 0.5f * (d.xx + d.yy);
		const float h = 0.5f * (d.xx - d.yy);
		const float q = std::sqrt(h * h + d.xy * d.xy);
		const float e1 = m + q, e2 = m - q;
		if (e1 <= hi && e2 >= lo)
			return;

		const float c1 = std::clamp(e1, lo, hi), c2 = std::clamp(e2, lo, hi);
		const float m2 = 0.5f * (c1 + c2), q2 = 0.5f * (c1 - c2);
		if (q < 1e-8f)
		{
			d = { m2, 0.f, m2 };
			return;
		}
		d = { m2 + q2 * h / q, q2 * d.xy / q, m2 - q2 * h / q };
	}


private:
	static float smooth_min(const float a, const float b, const float k)
	{
		if (k <= 0.f)
			return std::min(a, b);
		const float h = std::max(k - std::abs(a - b), 0.f) / k;
		return std::min(a, b) - h * h * k * 0.25f;
	}

	void build_rings(const std::vector<sf::Vector2f>& pos, const std::vector<float>& radii, const float zoom, SoftRings& rings)
	{
		using S = SoftBodySettings;
		constexpr int k_max_contacts = 4;
		struct Contact { float nx, ny, depth, face, delta; };

		rings.any = false;
		rings.n.clear();
		S::debug_tier2 = 0;
		if (!S::contact_squish || S::max_squash <= 0.f)
			return;

		const float q = S::governor ? S::quality : 1.f;
		if (q < 0.05f)
			return;
		const size_t cap = static_cast<size_t>(std::max(static_cast<float>(S::max_tier2_cells) * q, 0.f));

		const size_t n = std::min(pos.size(), radii.size());
		cand_.clear();
		float rmax = 0.f;
		sf::Vector2f lo{ std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
		sf::Vector2f hi{ -lo.x, -lo.y };
		for (size_t i = 0; i < n; ++i)
		{
			if (radii[i] * zoom < S::px_mesh)
				continue;
			cand_.push_back(static_cast<uint32_t>(i));
			rmax = std::max(rmax, radii[i]);
			lo = { std::min(lo.x, pos[i].x), std::min(lo.y, pos[i].y) };
			hi = { std::max(hi.x, pos[i].x), std::max(hi.y, pos[i].y) };
		}

		if (cand_.size() > cap)
			cand_.resize(cap);
		if (cand_.size() < 2)
			return;

		// uniform grid by counting sort
		const float w = hi.x - lo.x, h = hi.y - lo.y;
		const float cs = std::max({ 2.f * rmax * (1.f + std::max(S::skin, 0.f)), w / 128.f, h / 128.f, 1e-3f });
		const int gx = static_cast<int>(w / cs) + 1, gy = static_cast<int>(h / cs) + 1;

		cell_of_.resize(cand_.size());
		grid_start_.assign(static_cast<size_t>(gx) * static_cast<size_t>(gy) + 1, 0);
		for (size_t c = 0; c < cand_.size(); ++c)
		{
			const sf::Vector2f p = pos[cand_[c]];
			const int cx = std::clamp(static_cast<int>((p.x - lo.x) / cs), 0, gx - 1);
			const int cy = std::clamp(static_cast<int>((p.y - lo.y) / cs), 0, gy - 1);
			cell_of_[c] = static_cast<uint32_t>(cy * gx + cx);
			++grid_start_[cell_of_[c] + 1];
		}
		for (size_t k = 1; k < grid_start_.size(); ++k)
			grid_start_[k] += grid_start_[k - 1];
		grid_cursor_ = grid_start_;
		grid_items_.resize(cand_.size());
		for (size_t c = 0; c < cand_.size(); ++c)
			grid_items_[grid_cursor_[cell_of_[c]]++] = cand_[c];

		rings.n.assign(n, 0);
		rings.off.resize(n);
		rings.f.clear();

		for (size_t c = 0; c < cand_.size(); ++c)
		{
			const uint32_t i = cand_[c];
			const float ri = radii[i];
			const float px = ri * zoom;
			const float fade = soft_body_detail::smoothstep(S::px_mesh, S::px_mesh * 1.5f, px);

			Contact ct[k_max_contacts];
			int cc = 0;
			const int cx = static_cast<int>(cell_of_[c]) % gx, cy = static_cast<int>(cell_of_[c]) / gx;
			for (int yy = std::max(cy - 1, 0); yy <= std::min(cy + 1, gy - 1); ++yy)
				for (int xx = std::max(cx - 1, 0); xx <= std::min(cx + 1, gx - 1); ++xx)
				{
					const size_t g = static_cast<size_t>(yy * gx + xx);
					for (uint32_t t = grid_start_[g]; t < grid_start_[g + 1]; ++t)
					{
						const uint32_t j = grid_items_[t];
						if (j == i)
							continue;
						const float dx = pos[j].x - pos[i].x, dy = pos[j].y - pos[i].y;
						const float dist = std::hypot(dx, dy);
						const float rj = radii[j];
						if (dist < 1e-4f)
							continue;
						const float depth = (ri + rj - dist + S::skin * (ri + rj)) * fade;
						if (depth <= 1e-4f)
							continue;
						const float delta = std::min(rj / (ri + rj) * depth, S::max_squash * ri);
						const Contact k{ dx / dist, dy / dist, depth, ri - delta, delta };
						if (cc < k_max_contacts)
							ct[cc++] = k;
						else
						{
							int m = 0;
							for (int q = 1; q < k_max_contacts; ++q)
								if (ct[q].depth < ct[m].depth)
									m = q;
							if (k.depth > ct[m].depth)
								ct[m] = k;
						}
					}
				}
			if (cc == 0)
				continue;

			const int N = (px < 30.f || q < 0.5f) ? 12 : (px < 60.f ? 16 : 24);
			const auto& dirs = soft_ring_dirs(N);
			rings.n[i] = static_cast<uint8_t>(N);
			rings.off[i] = static_cast<uint32_t>(rings.f.size());
			for (int k = 0; k < N; ++k)
			{
				const sf::Vector2f u = dirs[static_cast<size_t>(k)];
				float base = 1.f;
				for (int q = 0; q < cc; ++q)
				{
					const float ca = u.x * ct[q].nx + u.y * ct[q].ny;
					base += S::bulge * (ct[q].delta / ri) * (1.f - ca * ca);
				}
				float f = base;
				for (int q = 0; q < cc; ++q)
				{
					const float ca = u.x * ct[q].nx + u.y * ct[q].ny;
					if (ca > 1e-3f)
						f = smooth_min(f, ct[q].face / (ri * ca), S::k_smooth);
				}
				rings.f.push_back(std::clamp(f, 0.3f, 1.5f));
			}
			++S::debug_tier2;
		}
		rings.any = S::debug_tier2 > 0;
	}

public:
	// Stretch (stateless) plus jelly. out[i] is the matrix for cell i. Returns false if nothing deforms.
	bool build(const std::vector<uint32_t>& ids, const std::vector<uint32_t>& ages,
		const std::vector<sf::Vector2f>& pos, const std::vector<sf::Vector2f>& vel, const std::vector<float>& radii,
		const uint64_t iteration, const float zoom, std::vector<SoftDeform>& out, SoftRings& rings)
	{
		using S = SoftBodySettings;
		bool any = build_stretch(vel, radii, zoom, out);
		build_rings(pos, radii, zoom, rings);
		any = any || rings.any;
	
		const auto now = clock::now();
		const float dt = std::min(std::chrono::duration<float>(now - last_time_).count(), 0.05f);
		last_time_ = now;
		++frame_;

		if (iteration < last_iter_)
			state_.clear();   // world reset
		const bool new_sim = iteration != last_iter_;
		last_iter_ = iteration;

		const size_t n = out.size();
		if (S::jelly_gain <= 0.f || ids.size() < n || ages.size() < n || n == 0)
			return any;

		float rsum = 0.f;
		for (size_t i = 0; i < n; ++i)
			rsum += radii[i];
		const float rmean = std::max(rsum / static_cast<float>(n), 1e-4f);

		const float inv_vref = 1.f / std::max(S::v_ref, 1e-3f);
		for (size_t i = 0; i < n; ++i)
		{
			const uint32_t id = ids[i];
			const float r = radii[i];
			const float fade = soft_body_detail::smoothstep(S::px_off, S::px_full, r * zoom);
			if (id >= k_max_id || fade <= 0.f || r <= 0.f)
				continue;

			if (id >= state_.size())
				state_.resize(std::max<size_t>(id + 1, state_.size() + state_.size() / 2));

			CellVisual& v = state_[id];
			const uint32_t age = ages[i];
			if (!v.live || v.last_seen + 1 != frame_ || age < v.last_age)
			{
				v = {};   // culled for a frame, dead, or slot reused by a newborn
				v.live = true;
				v.prev_vel = vel[i];
			}
			else if (new_sim)
			{
				// the interior keeps its old momentum: a change in the cell's velocity kicks it the other way
				const sf::Vector2f dv = vel[i] - v.prev_vel;
				v.vx -= S::jelly_gain * dv.x * inv_vref / r;
				v.vy -= S::jelly_gain * dv.y * inv_vref / r;
				v.prev_vel = vel[i];
			}

			const float mass = std::clamp(std::pow(r / rmean, 2.f * S::mass_exp), 0.25f, 4.f);
			const float ks = S::jelly_stiffness / mass;
			const float c = S::jelly_damping / std::sqrt(mass);

			v.vx += (-ks * v.qx - c * v.vx) * dt;
			v.vy += (-ks * v.qy - c * v.vy) * dt;
			v.qx += v.vx * dt;
			v.qy += v.vy * dt;

			const float mag = std::hypot(v.qx, v.qy);
			if (mag > S::jelly_max)
			{
				const float s = S::jelly_max / mag;
				v.qx *= s;
				v.qy *= s;
			}
			v.last_seen = frame_;
			v.last_age = age;

			if (mag < 1e-4f)
				continue;

			// stretch along the lag direction, volume kept
			const float qm = std::min(mag, S::jelly_max);
			const float dx = v.qx / mag, dy = v.qy / mag;
			const float along = 1.f + qm * fade;
			const float across = std::pow(along, -S::volume_keep);
			const float k = along - across;

			SoftDeform& d = out[i];
			d.xx += across - 1.f + k * dx * dx;
			d.xy += k * dx * dy;
			d.yy += across - 1.f + k * dy * dy;
			d.ox = v.qx * r * S::lag_shift * fade;
			d.oy = v.qy * r * S::lag_shift * fade;
			clamp_eigen(d, 0.55f, 1.6f);
			any = true;
		}
		return any;
	}
};