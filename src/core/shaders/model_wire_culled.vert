// Cached wireframe edges with GPU back-face culling and far/near clipping:
// binding 0 holds camera-independent edge geometry (endpoints and up to two
// adjacent face planes), binding 1 holds per-edge selection flags. Ordinary
// and selected passes draw the same cached buffers without CPU rebuilding.

#include "common.glsl"

SLOP_ATTRIBUTE(0) vec3 aStart;
SLOP_ATTRIBUTE(1) vec3 aEnd;
SLOP_ATTRIBUTE(2) vec4 aPlane0;
SLOP_ATTRIBUTE(3) vec4 aPlane1;
// Bit 0: triangle 0 highlighted (non-explicit). Bit 1: triangle 1 highlighted.
// Bit 2: explicit selected edge (always visible in selected pass).
// Bit 3: plane 0 valid. Bit 4: plane 1 valid.
SLOP_ATTRIBUTE(4) uint aEdgeFlags;

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 viewport;
	vec4 wireColor;
	vec4 selectionColor;
	vec4 widths;
	// xyz: camera eye/position, w: 1 for perspective.
	vec4 cameraEye;
	// x: 1 culls back faces, y: 1 clips at far clip (clip z < 0),
	// z: 0 ordinary pass / 1 selected pass, w: unused.
	vec4 cullParams;
};

SLOP_FLAT_OUT(0) vec4 vEnds;
SLOP_FLAT_OUT(1) vec2 vStroke;

void main()
{
	bool perspective = cameraEye.w > 0.5;
	bool cull = cullParams.x > 0.5;
	bool selectedPass = cullParams.z > 0.5;
	bool has0 = (aEdgeFlags & 8u) != 0u;
	bool has1 = (aEdgeFlags & 16u) != 0u;
	float f0 = perspective ? dot(aPlane0.xyz, cameraEye.xyz) - aPlane0.w : dot(aPlane0.xyz, cameraEye.xyz);
	float f1 = perspective ? dot(aPlane1.xyz, cameraEye.xyz) - aPlane1.w : dot(aPlane1.xyz, cameraEye.xyz);
	bool front0 = has0 && (!cull || f0 > 0.0);
	bool front1 = has1 && (!cull || f1 > 0.0);
	bool drawEdge = selectedPass
		? (((aEdgeFlags & 1u) != 0u && front0) || ((aEdgeFlags & 2u) != 0u && front1) || ((aEdgeFlags & 4u) != 0u))
		: (front0 || front1);
	if (!drawEdge) {
		vEnds = vec4(0.0);
		vStroke = vec2(0.0);
		gl_Position = SLOP_DISCARDED_POSITION;
		return;
	}
	vec4 a = viewProjection * vec4(aStart, 1.0);
	vec4 b = viewProjection * vec4(aEnd, 1.0);
	if (cullParams.y > 0.5) {
		if (a.z < 0.0 && b.z < 0.0) {
			vEnds = vec4(0.0);
			vStroke = vec2(0.0);
			gl_Position = SLOP_DISCARDED_POSITION;
			return;
		}
		if (a.z < 0.0) {
			a = mix(a, b, -a.z / (b.z - a.z));
		} else if (b.z < 0.0) {
			b = mix(b, a, -b.z / (a.z - b.z));
		}
	}
	float nearW = viewport.z;
	if (a.w < nearW && b.w < nearW) {
		vEnds = vec4(0.0);
		vStroke = vec2(0.0);
		gl_Position = SLOP_DISCARDED_POSITION;
		return;
	}
	if (a.w < nearW) {
		a = mix(a, b, (nearW - a.w) / (b.w - a.w));
	} else if (b.w < nearW) {
		b = mix(b, a, (nearW - b.w) / (a.w - b.w));
	}
	float width = selectedPass ? widths.y : widths.x;
	vStroke = vec2(width, selectedPass ? 1.0 : 0.0);
	vec2 start = (a.xy / a.w * 0.5 + 0.5) * viewport.xy;
	vec2 end = (b.xy / b.w * 0.5 + 0.5) * viewport.xy;
	vEnds = vec4(start, end);
	vec2 delta = end - start;
	float segmentLength = sqrt(dot(delta, delta));
	vec2 direction = segmentLength > 0.0 ? delta / segmentLength : vec2(1.0, 0.0);
	vec2 normal = vec2(-direction.y, direction.x);
	float reach = width * 0.5 + 0.75;
	int corner = SLOP_VERTEX_INDEX % 6;
	int quadCorner = corner < 3 ? corner : (corner == 3 ? 2 : (corner == 4 ? 1 : 3));
	float along = (quadCorner & 1) != 0 ? segmentLength + reach : -reach;
	float across = (quadCorner & 2) != 0 ? reach : -reach;
	vec2 pixel = start + direction * along + normal * across;
	vec2 ndc = pixel / viewport.xy * 2.0 - 1.0;
	gl_Position = SLOP_CLIP(vec4(ndc, 0.5, 1.0));
}
