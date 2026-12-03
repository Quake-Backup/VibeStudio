// Doom 3 materials, following draw_common.cpp and tr_render.cpp: the depth
// fill, one interaction a bump/diffuse/specular group for the preview light,
// the remaining stages with their texture matrices and texgens, and light
// materials projected onto a neutral test surface.
//
// mode.x:
//   0  the depth fill: black; with flag 1 (perforated) only where one of the
//      mode.w alpha-tested stages in samplerInfo 0..3 passes (params[k].x is its
//      threshold, params[k].y its colour's alpha)
//   1  an interaction (see interaction() for its flags)
//   2  a regular stage (see stage(); flag 1024 outputs alpha as greyscale)
//   3  a light material's stage over the test surface
//   4  UV grid inspection (flag 1 applies matrix 6)
//   5  normal map inspection (flag 4 samples tangent-space bump in slot 0 / matrix 0;
//      flag 8 shows world/geometry normal; otherwise flat tangent normal)

#include "material_common.glsl"

SLOP_VARYING_IN(0) vec3 vPosition;
SLOP_VARYING_IN(1) vec3 vNormal;
SLOP_VARYING_IN(2) vec3 vTangent;
SLOP_VARYING_IN(3) vec3 vBitangent;
SLOP_VARYING_IN(4) vec4 vTexCoord;
SLOP_VARYING_IN(5) vec4 vColor;
SLOP_VARYING_IN(6) float vDepth;

SLOP_FRAGMENT_OUT(0) vec4 outColor;

bool flag(int bit)
{
	return (mode.z & bit) != 0;
}

// R_DeriveLightData's box: light-space coordinates for a point.
vec3 lightCoordinates(vec3 position)
{
	vec3 local = position - light.xyz;
	vec3 radius = params[0].xyz;
	return vec3(0.5 + local.x / (2.0 * radius.x), 0.5 + local.y / (2.0 * radius.y), 0.5 + local.z / (2.0 * radius.z));
}

// Projection image (slot 3, matrix 3) times falloff image (slot 4), or a
// soft round spot and _quadratic when there are none.
float attenuation(vec3 position, bool projection, bool falloff)
{
	vec3 c = lightCoordinates(position);
	float projected = 0.0;
	if (projection) {
		vec3 sampled = sampleSlot(3, applyMatrix(3, c.xy), true, 0.0).rgb;
		projected = (sampled.r + sampled.g + sampled.b) / 3.0;
	} else {
		float dx = c.x - 0.5;
		float dy = c.y - 0.5;
		float d2 = (dx * dx + dy * dy) * 4.0;
		projected = (c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0) ? 0.0 : clamp(1.0 - d2, 0.0, 1.0);
	}
	float fall = 0.0;
	if (falloff) {
		// lightFalloffImage clamps to edge (TR_CLAMP); past the light's box
		// nothing is lit.
		fall = (c.z < 0.0 || c.z > 1.0) ? 0.0 : sampleSlotWrapped(4, vec2(c.z, 0.5), true, 0.0, 1).r;
	} else {
		float x = c.z * 32.0;
		float d = max(0.0, abs(x - 15.5) - 0.5);
		fall = (c.z < 0.0 || c.z > 1.0) ? 0.0 : pow(max(0.0, 1.0 - d / 16.0), 2.0);
	}
	return projected * fall;
}

vec3 tint(vec3 position, bool projection)
{
	vec3 lightColour = params[1].rgb;
	if (!projection) {
		return lightColour;
	}
	vec3 c = lightCoordinates(position);
	vec3 sampled = sampleSlot(3, applyMatrix(3, c.xy), true, 0.0).rgb;
	float mean = max(1.0e-6, (sampled.r + sampled.g + sampled.b) / 3.0);
	return lightColour * sampled / mean;
}

vec3 tangentSpace(vec3 direction, vec3 tangent, vec3 bitangent, vec3 normal)
{
	return normalize(vec3(dot(direction, tangent), dot(direction, bitangent), dot(direction, normal)));
}

// Flags: 1 projection image, 2 falloff image, 4 bump (slot 0, matrix 0),
// 8 diffuse (slot 1, matrix 1), 16 specular (slot 2, matrix 2), 32 specular
// lighting on, 64 BFG shading, 128 inverse vertex colour, 256 add the
// ambient light (params[4].x its level). params[2] and params[3] are the
// diffuse and specular stage colours.
vec3 shade(bool ambientLight)
{
	vec3 position = vPosition;
	bool projection = flag(1) && !ambientLight;
	float lit = attenuation(position, projection, flag(2));
	if (lit <= 0.0) {
		return vec3(0.0);
	}
	vec3 lightColour = tint(position, projection);
	vec3 normal = normalize(vNormal);
	vec3 tangent = normalize(vTangent);
	vec3 bitangent = normalize(vBitangent);
	vec2 st = vTexCoord.xy;
	vec3 bumped = vec3(0.0, 0.0, 1.0);
	if (flag(4)) {
		bumped = normalize(sampleSlot(0, applyMatrix(0, st), true, 0.0).rgb * 2.0 - 1.0);
	}
	vec3 toLight = normalize(light.xyz - position);
	vec3 toEye = normalize(eye.xyz - position);
	vec3 l = tangentSpace(toLight, tangent, bitangent, normal);
	if (ambientLight) {
		// Vanilla ambient lights read a fixed direction from _ambient.
		l = normalize(vec3(0.0, -0.77, 0.785));
	}
	vec3 v = tangentSpace(toEye, tangent, bitangent, normal);
	vec3 h = normalize(l + v);
	float nDotL = dot(bumped, l);
	if (nDotL <= 0.0) {
		return vec3(0.0);
	}
	float nDotH = max(0.0, dot(bumped, h));
	vec3 diffuse = vec3(0.0);
	if (flag(8)) {
		diffuse = sampleSlot(1, applyMatrix(1, st), true, 0.0).rgb * params[2].rgb;
	}
	vec3 specular = vec3(0.0);
	if (flag(16) && flag(32) && !ambientLight) {
		vec3 map = sampleSlot(2, applyMatrix(2, st), true, 0.0).rgb;
		float term = 0.0;
		if (flag(64)) {
			term = pow(nDotH, 10.0) * 2.0;
		} else {
			// _specularTable, then the specular map doubled.
			float f = max(0.0, 4.0 * nDotH - 3.0);
			term = f * f * 2.0;
		}
		specular = map * params[3].rgb * term;
	}
	float vertex = flag(128) ? 0.0 : 1.0;
	return (diffuse + specular) * (nDotL * lit * vertex) * lightColour;
}

vec4 interaction()
{
	vec3 added = shade(false);
	if (flag(256)) {
		vec3 base = shade(true);
		float level = params[4].x / max(1.0e-6, attenuation(vPosition, false, flag(2)));
		added += base * min(4.0, level);
	}
	return vec4(added, 0.0);
}

// The heatHaze programs: the frame so far (slot 7) read at the pixel's
// screen position moved by the normal map in slot 0, scrolled by params[3].xy;
// params[3].z is the strength, flag 64 scales it by the mask in slot 1, flag
// 128 by the vertex colour.
vec4 heatHaze()
{
	vec2 screen = vec2(gl_FragCoord.x / viewport.x, 1.0 - gl_FragCoord.y / viewport.y);
	vec2 bump = sampleSlot(0, vTexCoord.xy + params[3].xy, true, 0.0).xy * 2.0 - 1.0;
	float amount = params[3].z * 0.01;
	if (flag(64)) {
		amount *= sampleSlot(1, vTexCoord.xy, true, 0.0).r;
	}
	if (flag(128)) {
		amount *= vColor.r;
	}
	vec2 st = screen + bump * amount;
	ivec2 size = ivec2(viewport.xy);
	int x = clamp(int(st.x * float(size.x)), 0, size.x - 1);
	int y = clamp(int((1.0 - st.y) * float(size.y)), 0, size.y - 1);
	return vec4(texelFetch(tex7, ivec2(x, y), 0).rgb, 1.0) * color;
}

// The bumpyEnvironment program: the cube map in samplerInfo 0..5 seen in the
// view direction reflected about the normal, bent by the tangent-space
// normal map in slot 6 (matrix 6) with flag 512.
vec4 bumpyEnvironment()
{
	vec3 normal = normalize(vNormal);
	if (flag(512)) {
		vec3 local = sampleSlot(6, applyMatrix(6, vTexCoord.xy), true, 0.0).rgb * 2.0 - 1.0;
		normal = normalize(normalize(vTangent) * local.x + normalize(vBitangent) * local.y + normal * local.z);
	}
	vec3 view = normalize(vPosition - eye.xyz);
	vec3 reflected = view - normal * (2.0 * dot(normal, view));
	return cubeMap(reflected) * color;
}

// mode.w texgen: 0 the stage's coordinates, 1 normal, 2 reflect, 3 skybox,
// 4 wobblesky (params[0..2] its rotation rows), 5 screen. Flags: 1 bilinear,
// 2 a cube map in samplerInfo 0..5, 4 _currentRender (the frame so far, slot 7),
// 8 inverse vertex colour, 16 a 2D image in slot 0, 32 a heat haze (see
// heatHaze()), 256 a bumpy environment (see bumpyEnvironment()). The texture
// matrix is matrix 6; lighting.w the image's texels a world unit.
vec4 stage()
{
	if (flag(32)) {
		return heatHaze();
	}
	if (flag(256)) {
		return bumpyEnvironment();
	}
	vec3 position = vPosition;
	vec3 normal = normalize(vNormal);
	vec3 view = normalize(position - eye.xyz);
	bool bilinear = flag(1);
	int source = mode.w;
	vec4 fragment = vec4(0.0, 0.0, 0.0, 1.0);
	if (source >= 1 && source <= 4) {
		vec3 direction = normal;
		if (source == 2) {
			direction = view - normal * (2.0 * dot(normal, view));
		} else if (source == 3) {
			direction = position - eye.xyz;
		} else if (source == 4) {
			vec3 d = position - eye.xyz;
			direction = vec3(dot(d, params[0].xyz), dot(d, params[1].xyz), dot(d, params[2].xyz));
		}
		if (flag(2)) {
			fragment = cubeMap(direction);
		} else if (flag(16)) {
			vec3 unit = normalize(direction);
			fragment = sampleSlot(0, vec2(0.5 + unit.y * 0.5, 0.5 - unit.z * 0.5), bilinear, 0.0);
		}
	} else {
		vec2 st = vTexCoord.xy;
		bool renderTarget = flag(4);
		if (source == 5 || renderTarget) {
			st = vec2(gl_FragCoord.x / viewport.x, 1.0 - gl_FragCoord.y / viewport.y);
		}
		st = applyMatrix(6, st);
		if (renderTarget) {
			ivec2 size = ivec2(viewport.xy);
			int x = clamp(int(st.x * float(size.x)), 0, size.x - 1);
			int y = clamp(int((1.0 - st.y) * float(size.y)), 0, size.y - 1);
			fragment = vec4(texelFetch(tex7, ivec2(x, y), 0).rgb, 1.0);
		} else if (flag(2)) {
			fragment = cubeMap(normal);
		} else if (flag(16)) {
			float obliquity = abs(dot(normal, view));
			float lod = bilinear ? mipLevel(vDepth, obliquity, lighting.w) : 0.0;
			fragment = sampleSlot(0, st, bilinear, lod);
		}
	}
	fragment *= color;
	if (flag(8)) {
		fragment = vec4(0.0);
	}
	if (flag(1024)) {
		float alpha = clamp(fragment.a, 0.0, 1.0);
		return vec4(alpha, alpha, alpha, 1.0);
	}
	return fragment;
}

vec4 uvGrid()
{
	vec2 uv = flag(1) ? applyMatrix(6, vTexCoord.xy) : vTexCoord.xy;
	vec2 cell = fract(uv * 4.0);
	bool minor = wrapIndex(int(floor(uv.x * 4.0)) + int(floor(uv.y * 4.0)), 2) == 0;
	bool major = wrapIndex(int(floor(uv.x)) + int(floor(uv.y)), 2) == 0;
	float gridLine = (cell.x < 0.05 || cell.y < 0.05) ? 1.0 : 0.0;
	vec2 tile = fract(uv);
	float tileEdge = (tile.x < 0.025 || tile.y < 0.025) ? 1.0 : 0.0;
	vec3 base = minor ? (major ? vec3(0.74, 0.77, 0.82) : vec3(0.64, 0.68, 0.74))
					  : (major ? vec3(0.28, 0.31, 0.36) : vec3(0.21, 0.24, 0.28));
	base = mix(base, vec3(tile.x, tile.y, 0.35), 0.26);
	base = mix(base, vec3(0.12, 0.14, 0.17), gridLine * 0.45);
	base = mix(base, vec3(0.91, 0.52, 0.10), tileEdge);
	return vec4(base, 1.0);
}

vec4 normalView()
{
	if (flag(4)) {
		vec3 sampled = sampleSlot(0, applyMatrix(0, vTexCoord.xy), flag(1), 0.0).rgb * 2.0 - 1.0;
		vec3 n = length(sampled) > 1.0e-5 ? normalize(sampled) : vec3(0.0, 0.0, 1.0);
		return vec4(n * 0.5 + 0.5, 1.0);
	}
	if (flag(8)) {
		return vec4(normalize(vNormal) * 0.5 + 0.5, 1.0);
	}
	return vec4(0.5, 0.5, 1.0, 1.0);
}

// Flags: 1 projection image, 2 falloff image, 4 an ambient light (no
// facing), 8 a blend light (drawn with the stage's own blend).
vec4 lightStage()
{
	vec3 position = vPosition;
	bool projection = flag(1);
	float lit = attenuation(position, projection, flag(2));
	if (lit <= 0.0) {
		discard;
	}
	vec3 colour = tint(position, projection);
	if (flag(8)) {
		return vec4(colour / 2.0 * lit, 1.0);
	}
	vec3 toLight = normalize(light.xyz - position);
	float nDotL = flag(4) ? 1.0 : max(0.0, dot(normalize(vNormal), toLight));
	// The test surface: mid grey, a faint checker so motion reads.
	vec2 st = vTexCoord.xy;
	bool lighter = wrapIndex(int(floor(st.x * 4.0)) + int(floor(st.y * 4.0)), 2) == 0;
	float albedo = lighter ? 0.55 : 0.45;
	return vec4(colour * (albedo * nDotL * lit), 0.0);
}

void main()
{
	int program = mode.x;
	if (program == 0) {
		if (flag(1)) {
			bool passed = false;
			for (int k = 0; k < 4; ++k) {
				if (k >= mode.w) {
					break;
				}
				float alpha = sampleSlot(k, applyMatrix(k, vTexCoord.xy), true, 0.0).a * params[k].y;
				if (alpha > params[k].x) {
					passed = true;
					break;
				}
			}
			if (!passed) {
				discard;
			}
		}
		outColor = vec4(0.0, 0.0, 0.0, 1.0);
		return;
	}
	if (program == 1) {
		outColor = interaction();
		return;
	}
	if (program == 2) {
		outColor = stage();
		return;
	}
	if (program == 4) {
		outColor = uvGrid();
		return;
	}
	if (program == 5) {
		outColor = normalView();
		return;
	}
	outColor = lightStage();
}
