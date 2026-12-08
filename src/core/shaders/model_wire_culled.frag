// Wireframe edge coverage for GPU-culled cached edge buffers.

#include "common.glsl"

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 viewport;
	vec4 wireColor;
	vec4 selectionColor;
	vec4 widths;
	vec4 cameraEye;
	vec4 cullParams;
};

#include "model_wire_body.glsl"
