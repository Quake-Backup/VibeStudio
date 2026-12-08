// Wireframe edge coverage: the stroke integrated over each square pixel,
// with square caps and the selected-edge dash pattern anchored at the
// leftmost (then topmost) endpoint, so a pattern never reverses with the
// direction an edge happens to be stored in. Output is premultiplied.

#include "common.glsl"

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 viewport;
	vec4 wireColor;
	vec4 selectionColor;
	vec4 widths;
};

#include "model_wire_body.glsl"
