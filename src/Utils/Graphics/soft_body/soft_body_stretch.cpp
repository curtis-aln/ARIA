#include "soft_body_stretch.h"

#include <algorithm>
#include <cmath>

#include "soft_body_math.h"

namespace soft_body
{
	bool build_speed_stretch(const std::vector<sf::Vector2f>& velocities, const std::vector<float>& radii,
		const float zoom, std::vector<CellDeformation>& deformations)
	{
		using S = SoftBodySettings;
		const size_t cell_count = std::min(velocities.size(), radii.size());
		deformations.resize(cell_count);

		float fastest_ratio = 0.f;
		size_t stretched = 0;
		for (size_t i = 0; i < cell_count; ++i)
		{
			deformations[i] = {};
			const float radius = radii[i];
			const float fade = screen_fade(radius, zoom);
			if (fade <= 0.f || radius <= 0.f)
				continue;

			const float speed = std::hypot(velocities[i].x, velocities[i].y);
			const float speed_ratio = speed / radius;
			fastest_ratio = std::max(fastest_ratio, speed_ratio);

			const float amount = S::max_stretch * fade
				* smoothstep(S::stretch_speed_min, S::stretch_speed_full, speed_ratio);
			if (amount <= 0.f || speed < 1e-6f)
				continue;

			deformations[i].add_directional_stretch(velocities[i].x / speed, velocities[i].y / speed,
				amount, S::volume_preservation);
			++stretched;
		}

		SoftBodyStats::fastest_speed_ratio = fastest_ratio;
		SoftBodyStats::stretched_cells = stretched;
		return stretched > 0;
	}
}