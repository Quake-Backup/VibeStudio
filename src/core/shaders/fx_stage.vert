// Visual Effects 3D preview vertex shader (core/fx_render.cpp).
// Handles fullscreen studio backdrop (mode.x == 0), dynamically lit 3D stage
// geometry (mode.x == 1), lit 3D FX models/debris (mode.x == 2), and
// textured/procedural particles, beams, ribbons, decals and electricity (mode.x == 3).

#include "common.glsl"

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 eye;
	vec4 lightPos[4];
	vec4 lightColor[4];
	ivec4 mode;
	vec4 params[3];
};

SLOP_ATTRIBUTE(0) vec3 aPosition;
SLOP_ATTRIBUTE(1) vec3 aNormal;
SLOP_ATTRIBUTE(2) vec2 aTexCoord;
SLOP_ATTRIBUTE(3) vec4 aColor;

SLOP_VARYING_OUT(0) vec3 vPosition;
SLOP_VARYING_OUT(1) vec3 vNormal;
SLOP_VARYING_OUT(2) vec2 vTexCoord;
SLOP_VARYING_OUT(3) vec4 vColor;

void main()
{
	vPosition = aPosition;
	vNormal = aNormal;
	vTexCoord = aTexCoord;
	vColor = aColor;
	if (mode.x == 0) {
		gl_Position = SLOP_CLIP(vec4(aPosition.xy, 0.9999, 1.0));
		return;
	}
	gl_Position = SLOP_CLIP(viewProjection * vec4(aPosition, 1.0));
}
