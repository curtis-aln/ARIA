#pragma once

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "backdrop_layers.h"
#include "backdrop_palette.h"

#include "../../camera/camera_frame.h"

// Turns layers into sprite quads. Render thread only.
namespace backdrop
{
	inline constexpr float       k_world_depth = 1.f;   // depth of the world plane, where the lens rests
	inline constexpr std::size_t k_verts_per_quad = 6;

	struct Frame
	{
		sf::Vector2<double> center;      // camera centre in world units
		sf::Vector2f        half_window; // half the size of the target being filled, pixels
		sf::Vector2f        pivot;       // target pixel where the camera centre lands
		float               zoom;
		float               intensity;
		float               density;
		float               parallax;
		double              time;
		Palette             palette;
		bool                dof;           // depth of field on
		float               focus_depth;   // depth the lens is focused at; 1 = the world plane
		float               dof_width;
		float               bokeh_growth;
		float               patchiness;    // 0 = even scatter
		float               patch_scale;   // tiles
		float               jitter;        // Brownian jitter, 0 = off
		float               swirl;         // coherent currents, 0 = off
		float               flow_shear;    // per layer flow direction spread, 0 = one shared current
		float               dark_objects;  // share of sprites drawn as light blockers, 0 = off
		bool                align_to_flow; // thread-like sprites point along the current

		double              rotation = 0.0;   // view rotation in radians (clockwise), 0 = upright
	};

	struct LayerCtx
	{
		const BackdropLayer& layer;
		int                      index;
		double                   scale;  // pixels per layer unit
		sf::Vector2<double>      center; // layer-space point under the screen centre (camera minus drift)
		std::array<sf::Color, 3> tint;
		float                    soft_chance; // chance a sprite is soft, after the focus has been applied
		float                    growth;      // size multiplier from defocus, 1 = unchanged
		double                   flow_angle;  // screen direction this layer's current runs in, radians

		CameraFrame              view;        // layer space to screen pixels, including the camera rotation
	};

	struct TileCtx
	{
		double size_layer; // tile size in layer units
		double size_px;    // tile size on screen
		int    octave;
		float  weight;     // cross-fade weight of this octave
		float  p_present;
	};

	struct Batch
	{
		std::vector<sf::Vertex>& verts;
		std::size_t              max_verts;
		std::vector<sf::Vertex>* dark = nullptr;   // light blockers; nullptr = every sprite is additive
		std::size_t              max_dark_verts = 0;
	};

	struct Instance
	{
		sf::Vector2f screen;
		float        size_px;
		float        angle;
		int          shape;
		int          softness;
	};

	// pixels per layer unit
	double layer_scale(float zoom, float depth, float parallax);

	void push_quad(std::vector<sf::Vertex>& out, const Instance& in, sf::Color color);

	// Returns false once the batch is full.
	bool emit_slot(Batch& out, const Frame& f, const LayerCtx& ctx, const TileCtx& tile,
		std::int64_t tx, std::int64_t ty, int slot);

	void emit_octave(Batch& out, const Frame& f, const LayerCtx& ctx, int octave, float weight);

	void emit_layer(Batch& out, const Frame& f, const BackdropLayer& layer, int index, const sf::Vector2<double>& offset);
}