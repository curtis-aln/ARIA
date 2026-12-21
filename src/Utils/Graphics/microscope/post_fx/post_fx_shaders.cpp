#include "post_fx_shaders.h"

namespace post_fx_detail
{
    // Shared by both shaders. d_scale folds the aspect correction and the corner normalisation into
    // one vec2, so d = 0 at the centre and 1 at the corners for any window shape.
    //
    // Illumination only ever darkens (the result is in [1 - tilt, 1]) so that it also works in the
    // multiply-blended vignette-only pass, where a value above 1 would be clamped away.
    const std::string k_common = R"(
uniform vec2  inv_res;
uniform vec2  d_scale;
uniform float vig_strength, vig_radius, vig_soft;
uniform vec2  illum_dir;
uniform float illum_bias;

float corner_dist(vec2 uv) { return length((uv - 0.5) * d_scale); }
float vignette(float d)    { return 1.0 - vig_strength * smoothstep(vig_radius, vig_radius + vig_soft, d); }

// sp is the screen position in 0..1. Uses gl_FragCoord-based coordinates in both shaders so the
// uneven lighting does not flip when the frame copy path is switched on or off.
float illumination(vec2 sp) { return illum_bias + dot(sp - 0.5, illum_dir); }
)";

    // Imaging modes. Must come after tex / taps / hash12 / fetch. Mirrors image_mode.h; k_taps must be 12.
    const std::string k_imaging = R"(
uniform int   img_mode;
uniform vec4  img_p0, img_p1;
uniform vec3  img_c0, img_c1, img_c2;
uniform float img_bleach;
uniform vec2  img_stain;
uniform vec3  img_bg;

float luma3(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 ramp3(float v, vec3 a, vec3 b, vec3 c)
{
    v = clamp(v, 0.0, 1.0);
    if (v < 0.35) return a * (v / 0.35);
    if (v < 0.75) return mix(a, b, (v - 0.35) / 0.4);
    return mix(b, c, (v - 0.75) / 0.25);
}

// Mean luma of the 12-tap disc of radius r px, with the clear colour removed.
float ring_luma(vec2 uv, float r, vec3 bg)
{
    vec2 texel = r * inv_res;
    float s = 0.0;
    for (int i = 0; i < 12; i++)
        s += luma3(max(texture2D(tex, uv + taps[i] * texel).rgb - bg, 0.0));
    return s / 12.0;
}

vec2 rgb_to_hs(vec3 c)
{
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    float d  = mx - mn;
    if (d < 1e-6) return vec2(0.0);
    float h;
    if (mx == c.r)      h = mod((c.g - c.b) / d, 6.0);
    else if (mx == c.g) h = (c.b - c.r) / d + 2.0;
    else                h = (c.r - c.g) / d + 4.0;
    return vec2(fract(h / 6.0), d / mx);
}

float hwin(float h, float c, float width, float gate)
{
    float d = abs(h - c);
    d = min(d, 1.0 - d);
    return (1.0 - smoothstep(0.0, width, d)) * gate;
}

vec3 imaging(vec3 col, vec2 uv)
{
    if (img_mode == 1)   // darkfield: p0 = rim, body, glow, edge_px | p1.x = hue_keep | c = ramp
    {
        float L    = luma3(col);
        float ring = ring_luma(uv, img_p0.w, vec3(0.0));
        float v    = clamp(L * img_p0.y + max(L - ring, 0.0) * img_p0.x + ring * img_p0.z, 0.0, 1.0);
        vec3 tinted = ramp3(v, img_c0, img_c1, img_c2);
        vec3 keep   = col * (v / max(L, 0.001));
        return clamp(mix(tinted, keep, img_p1.x), 0.0, 1.0);
    }
    if (img_mode == 2)   // fluorescence: p0 = gain, gamma, noise, multi | p1 = hue centres, width | c = emission
    {
        float L   = luma3(col);
        float sig = pow(max(L, 0.0), img_p0.y) * img_p0.x * img_bleach;
        vec3 w = vec3(1.0, 0.0, 0.0);
        if (img_p0.w > 0.5)
        {
            vec2  hs   = rgb_to_hs(col);
            float gate = smoothstep(0.12, 0.30, hs.y);
            float wd   = max(img_p1.w, 0.001);
            w = vec3(hwin(hs.x, img_p1.x, wd, gate), hwin(hs.x, img_p1.y, wd, gate), hwin(hs.x, img_p1.z, wd, gate));
            float sum = w.x + w.y + w.z;
            if (sum > 1.0) { w /= sum; sum = 1.0; }
            w.x += 1.0 - sum;
        }
        vec3  emit = img_c0 * w.x + img_c1 * w.y + img_c2 * w.z;
        float n    = (hash12(floor(gl_FragCoord.xy) + grain_seed) - 0.5) * img_p0.z * sqrt(sig + 0.02);
        return clamp(emit * (sig + n), 0.0, 1.0);
    }
    if (img_mode == 3)   // phase: p0 = grey, body, halo, shade | p1 = r_in, r_out, polarity | c0 = tint
    {
        float L  = luma3(max(col - img_bg, 0.0));
        float Li = ring_luma(uv, img_p1.x, img_bg);
        float Lo = ring_luma(uv, img_p1.y, img_bg);
        float v  = img_p0.x + img_p1.z * (-L * img_p0.y + max(Li - L, 0.0) * img_p0.z + max(Lo - Li, 0.0) * img_p0.w);
        return clamp(img_c0 * clamp(v, 0.0, 1.0), 0.0, 1.0);
    }
    if (img_mode == 4)   // stained: p0 = strength, vibrance, edge_dark, edge_px | p1 = core lo/hi, body lo/hi | c = kA, kB, light
    {
        float L    = luma3(max(col - img_bg, 0.0));
        float ring = (img_p0.z > 0.0) ? ring_luma(uv, img_p0.w, img_bg) : 0.0;
        float edge = max(L - ring, 0.0);
        float core = smoothstep(img_p1.x, img_p1.y, L);
        float body = smoothstep(img_p1.z, img_p1.w, L) * (1.0 - core);
        vec3  ab   = (img_c0 * core * img_stain.x + img_c1 * body * img_stain.y) * img_p0.x + vec3(edge * img_p0.z);
        vec3  t    = img_c2 * exp(-ab);
        vec3  neutral = img_c2 * (luma3(t) / max(luma3(img_c2), 0.001));
        return clamp(mix(neutral, t, img_p0.y), 0.0, 1.0);
    }
    return col;
}


)";

const std::string k_img_frag = k_common + R"(
uniform sampler2D tex;
uniform vec2  taps[)" + std::to_string(k_taps) + R"(];
uniform vec2  grain_seed;

float hash12(vec2 p)   // same as in k_dof_frag
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
)" + k_imaging + R"(
void main()
{
    vec2 uv = gl_TexCoord[0].xy;
    gl_FragColor = vec4(imaging(texture2D(tex, uv).rgb, uv), 1.0);
}
)";

    // Depth of field + chromatic aberration + vignette + uneven lighting + grain.
    // Tap offsets are precomputed on the CPU (they're identical for every pixel).
    const std::string k_dof_frag = k_common + R"(
uniform sampler2D tex;
uniform vec2  taps[)" + std::to_string(k_taps) + R"(];
uniform float focus_strength, focus_radius, blur_px, world_blur_px;
uniform float ca_px;
uniform float grain_amount, grain_size;
uniform vec2  grain_seed;

// Cheap hash with good precision for pixel coordinates up to a few thousand.
float hash12(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Red and blue are read either side of green along the radius. With ca_px = 0 this is one plain read.
vec3 fetch(vec2 p, vec2 shift)
{
    if (ca_px <= 0.0)
        return texture2D(tex, p).rgb;
        return vec3(texture2D(tex, p + shift).r, texture2D(tex, p).g, texture2D(tex, p - shift).b);
}
)" + k_imaging + R"(
void main()
{
    vec2  uv = gl_TexCoord[0].xy;
    float d  = corner_dist(uv);

    // Lateral colour error: zero on the axis, ca_px pixels at the corner, growing with d squared.
    vec2 radial = (uv - 0.5) / inv_res;
    radial /= max(length(radial), 0.0001);
    vec2 shift = radial * (ca_px * d * d) * inv_res;

    vec3 col = fetch(uv, shift);

    float defocus = max(focus_strength * smoothstep(focus_radius, 1.0, d) * blur_px, world_blur_px);
    if (defocus > 0.3)
    {
        vec2 texel = defocus * inv_res;
        vec3 acc = col;
        for (int i = 0; i < )" + std::to_string(k_taps) + R"(; i++)
            acc += fetch(uv + taps[i] * texel, shift);
        col = acc / )" + std::to_string(k_taps + 1) + R"(.0;
    }

	if (img_mode != 0) col = imaging(col, uv);

    col *= vignette(d) * illumination(gl_FragCoord.xy * inv_res);

    // Grain is re-rolled every frame (grain_seed changes) and fades out as the pixel gets brighter.
    float lum = dot(col, vec3(0.299, 0.587, 0.114));
    float n   = hash12(floor(gl_FragCoord.xy / grain_size) + grain_seed) - 0.5;
    col += n * grain_amount * (1.0 - lum);

    gl_FragColor = vec4(col, 1.0);
}
)";



    // Vignette and uneven lighting only: no texture read. Drawn with multiply blending over the finished
    // frame, so the whole-frame copy isn't needed.
    const std::string k_vig_frag = k_common + R"(
void main()
{
    vec2  sp = gl_FragCoord.xy * inv_res;
    float v  = vignette(corner_dist(sp)) * illumination(sp);
    gl_FragColor = vec4(v, v, v, 1.0);
}
)";
}