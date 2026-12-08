// Opaque fast path for model and level surfaces. Matches model_surface.frag
// for fully opaque geometry (flat faces and opaque skins), without any discard
// statements so GPUs can reject occluded fragments with hardware early-Z.

#include "common.glsl"

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 cameraEye;
	vec4 light;
	vec4 hatchColor;
	vec4 edgeColor;
	vec4 hoverColor;
	vec4 selectionColor;
	vec4 highlightColor;
	vec4 params;
	ivec4 iparams;
	vec4 view;
	vec4 fogColor;
	vec4 gridParams;
};

// The surface's opaque skin, premultiplied.
SLOP_SAMPLER(0) tex0;
// The modeller's Game preview glow layer, read when params.w is 1.
SLOP_SAMPLER(1) tex1;

SLOP_VARYING_IN(0) vec2 vUv;
SLOP_VARYING_IN(1) vec3 vBarycentricW;
SLOP_FLAT_IN(2) vec4 vShade;
SLOP_FLAT_IN(3) int vTriangle;
SLOP_FLAT_IN(4) uint vFlags;
SLOP_VARYING_IN(5) vec3 vWorld;

SLOP_FRAGMENT_OUT(0) vec4 outColor;
SLOP_FRAGMENT_OUT(1) int outTriangle;
SLOP_FRAGMENT_OUT(2) float outDepth;

vec4 tint(vec4 base, vec4 overlay)
{
	return vec4(base.rgb * (1.0 - overlay.a) + overlay.rgb * base.a * overlay.a, base.a);
}

void main()
{
	vec4 color;
	if ((vFlags & 32u) != 0u) {
		vec4 texel = texture(tex0, vUv);
		color = vec4(floor(texel.rgb * 255.0 * vShade.r + 0.5) / 255.0, 1.0);
		if (params.w > 0.5) {
			vec3 glow = texture(tex1, vUv).rgb;
			color.rgb = min(color.rgb + glow, vec3(1.0));
		}
	} else {
		color = vShade;
	}

	float ratio = params.x;
	if (view.z > 0.0) {
		uint axis = (vFlags >> 9u) & 3u;
		vec2 gridPoint = axis == 0u ? vWorld.yz : (axis == 1u ? vWorld.xz : vWorld.xy);
		vec2 gridCell = gridPoint / max(view.z, 1.0e-6);
		vec2 cellsPerPixel = vec2(length(vec2(dFdx(gridCell.x), dFdy(gridCell.x))), length(vec2(dFdx(gridCell.y), dFdy(gridCell.y))));
		if ((vFlags & 2048u) != 0u) {
			vec2 safeCpp = max(cellsPerPixel, vec2(1.0e-6));
			vec2 minorSpacing = 1.0 / safeCpp;
			vec2 minorPixels = abs(fract(gridCell + 0.5) - 0.5) / safeCpp;
			float minorHalf = 0.5 * gridParams.y + 0.5;
			vec2 minorCov = clamp(vec2(minorHalf) - minorPixels, 0.0, 1.0);
			vec2 minorFade = clamp((minorSpacing - 6.0 * ratio) / (6.0 * ratio), 0.0, 1.0);
			float minorLine = max(minorCov.x * minorFade.x, minorCov.y * minorFade.y);

			vec2 majorCell = gridCell * 0.125;
			vec2 majorCpp = safeCpp * 0.125;
			vec2 majorSpacing = 1.0 / majorCpp;
			vec2 majorPixels = abs(fract(majorCell + 0.5) - 0.5) / majorCpp;
			vec2 majorCov = clamp(vec2(minorHalf + 0.15) - majorPixels, 0.0, 1.0);
			vec2 majorFade = clamp((majorSpacing - 5.0 * ratio) / (6.0 * ratio), 0.0, 1.0);
			float majorLine = max(majorCov.x * majorFade.x, majorCov.y * majorFade.y);

			vec2 axisPixels = abs(gridCell) / safeCpp;
			vec2 axisCov = clamp(vec2(minorHalf + 0.35) - axisPixels, 0.0, 1.0);
			float axisLine = max(axisCov.x * majorFade.x, axisCov.y * majorFade.y);

			float baseAlpha = max(minorLine * 0.45, majorLine * 0.95) * gridParams.x;
			float axisAlpha = axisLine * 1.35 * gridParams.x;
			float totalAlpha = max(baseAlpha, axisAlpha);
			if (totalAlpha > 0.001) {
				float luma = dot(color.rgb, vec3(0.299, 0.587, 0.114));
				bool brightFace = luma > 0.58;
				vec3 gridTint = brightFace ? vec3(0.10, 0.12, 0.16) : vec3(0.72, 0.77, 0.86);
				vec3 axisTint = brightFace ? vec3(0.16, 0.24, 0.38) : vec3(0.46, 0.58, 0.78);
				vec3 lineColor = axisAlpha > baseAlpha ? axisTint : gridTint;
				color = tint(color, vec4(lineColor, min(totalAlpha, 0.85)));
			}
		}
	}
	if (fogColor.a > 0.0) {
		float eyeDistance = cameraEye.w > 0.5 ? length(vWorld - cameraEye.xyz) : gridParams.z - dot(vWorld, cameraEye.xyz);
		float ramp = clamp((eyeDistance - view.x) / max(view.y - view.x, 1.0e-3), 0.0, 1.0);
		color = tint(color, vec4(fogColor.rgb, fogColor.a * ramp));
	}
	float diagonal = (gl_FragCoord.x + gl_FragCoord.y) / ratio;
	if ((vFlags & 1u) != 0u && mod(diagonal, 8.0) < 1.2) {
		color = tint(color, hatchColor);
	}
	if (gridParams.w < 0.5) {
		vec3 barycentric = vBarycentricW * gl_FragCoord.w;
		vec3 gradient = vec3(length(vec2(dFdx(barycentric.x), dFdy(barycentric.x))),
			length(vec2(dFdx(barycentric.y), dFdy(barycentric.y))),
			length(vec2(dFdx(barycentric.z), dFdy(barycentric.z))));
		vec3 edgeDistance = barycentric / max(gradient, vec3(1.0e-20));
		bool marked = false;
		for (int edge = 0; edge < 3; ++edge) {
			if ((vFlags & (4u << uint(edge))) != 0u && edgeDistance[edge] <= 2.8 * ratio && mod(diagonal, 9.0) < 6.0) {
				color = tint(color, selectionColor);
				marked = true;
				break;
			}
		}
		bool hovered = (vFlags & 2u) != 0u;
		if (!marked && (params.y > 0.5 || hovered)) {
			float width = (hovered ? 1.8 : 0.9) * ratio;
			for (int edge = 0; edge < 3; ++edge) {
				if (!hovered && (vFlags & (64u << uint(edge))) != 0u) {
					continue;
				}
				if (edgeDistance[edge] <= width) {
					color = tint(color, hovered ? hoverColor : edgeColor);
					break;
				}
			}
		}
	}
	outColor = color;
	outTriangle = vTriangle;
	outDepth = gl_FragCoord.z;
}
