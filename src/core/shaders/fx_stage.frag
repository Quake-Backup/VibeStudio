// Visual Effects 3D preview fragment shader (core/fx_render.cpp).
//
// mode.x:
//   0  Studio backdrop gradient (params[0] top, params[1] bottom)
//   1  Lit 3D studio stage floor / impact wall / pedestal with antialiased grid
//      and real-time dynamic FX point lights
//   2  Lit 3D FX model / debris mesh with studio key + dynamic FX point lights
//   3  FX primitive (billboard, oriented quad, beam, tail, trail, cylinder,
//      electricity, decal) sampling tex0 (mode.y == 0) or procedural GPU shapes:
//        1 = soft radial glow / fireball
//        2 = wispy layered smoke puff
//        3 = hot spark core
//        4 = expanding shockwave ring
//        5 = plasma / laser beam core
//        6 = charred scorch decal
//        7 = high-voltage lightning bolt core

#include "common.glsl"

SLOP_UNIFORMS {
	mat4 viewProjection;
	vec4 eye;
	vec4 lightPos[4];
	vec4 lightColor[4];
	ivec4 mode;
	vec4 params[3];
};

SLOP_SAMPLER(0) tex0;

SLOP_VARYING_IN(0) vec3 vPosition;
SLOP_VARYING_IN(1) vec3 vNormal;
SLOP_VARYING_IN(2) vec2 vTexCoord;
SLOP_VARYING_IN(3) vec4 vColor;

SLOP_FRAGMENT_OUT(0) vec4 outColor;

float hash21(vec2 p)
{
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

float valueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	float a = hash21(i);
	float b = hash21(i + vec2(1.0, 0.0));
	float c = hash21(i + vec2(0.0, 1.0));
	float d = hash21(i + vec2(1.0, 1.0));
	return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float fbmNoise(vec2 p)
{
	float sum = 0.0;
	float amp = 0.55;
	for (int i = 0; i < 3; ++i) {
		sum += amp * valueNoise(p);
		p = p * 2.07 + vec2(13.1, 7.7);
		amp *= 0.5;
	}
	return sum;
}

vec3 accumulateFxLights(vec3 pos, vec3 normal, vec3 viewDir, float specPower, float specScale)
{
	int count = clamp(mode.w, 0, 4);
	vec3 total = vec3(0.0);
	for (int i = 0; i < 4; ++i) {
		if (i >= count) {
			break;
		}
		float radius = lightPos[i].w;
		if (radius <= 0.001) {
			continue;
		}
		vec3 delta = lightPos[i].xyz - pos;
		float dist = length(delta);
		if (dist >= radius) {
			continue;
		}
		vec3 lDir = delta / max(dist, 0.0001);
		float ndl = max(dot(normal, lDir), 0.0);
		float att = 1.0 - dist / radius;
		att = att * att;
		vec3 lCol = lightColor[i].rgb * lightColor[i].w;
		vec3 halfVec = normalize(lDir + viewDir);
		float spec = pow(max(dot(normal, halfVec), 0.0), specPower) * specScale;
		total += lCol * att * (ndl + spec);
	}
	return total;
}

vec4 proceduralFxSample(int shape, vec2 uv)
{
	vec2 centered = uv * 2.0 - 1.0;
	float r = length(centered);
	if (shape == 1) {
		// Soft radial glow / fireball with hot core.
		float soft = smoothstep(1.0, 0.0, r);
		float core = smoothstep(0.62, 0.0, r);
		float alpha = soft * soft;
		vec3 col = mix(vec3(0.95), vec3(1.85), core * core);
		return vec4(col, alpha);
	}
	if (shape == 2) {
		// Billowing wispy smoke puff.
		float radial = smoothstep(1.0, 0.12, r);
		float n = fbmNoise(uv * 4.2 + vec2(0.37, 0.91));
		float wisp = smoothstep(0.22, 0.85, radial * (0.62 + 0.58 * n));
		float shade = 0.72 + 0.35 * (1.0 - uv.y) + 0.18 * n;
		return vec4(vec3(shade), wisp);
	}
	if (shape == 3) {
		// Crisp hot spark / ember.
		float core = exp(-r * r * 6.5);
		float halo = smoothstep(1.0, 0.0, r) * 0.45;
		float intensity = clamp(core + halo, 0.0, 1.0);
		vec3 col = mix(vec3(1.0), vec3(1.65), core);
		return vec4(col, intensity);
	}
	if (shape == 4) {
		// Expanding shockwave ring.
		float band = 1.0 - smoothstep(0.0, 0.24, abs(r - 0.74));
		float innerGlow = smoothstep(0.76, 0.20, r) * 0.22;
		float alpha = clamp(band * band * 1.25 + innerGlow * smoothstep(0.0, 0.32, r), 0.0, 1.0);
		vec3 col = mix(vec3(1.05), vec3(1.85), band);
		return vec4(col, alpha);
	}
	if (shape == 5) {
		// Camera-aligned energy beam / ribbon core.
		float across = abs(uv.y * 2.0 - 1.0);
		float core = exp(-across * across * 9.0);
		float glow = smoothstep(1.0, 0.0, across) * 0.55;
		float endFade = smoothstep(0.0, 0.06, uv.x) * smoothstep(1.0, 0.94, uv.x);
		float alpha = clamp((core + glow) * endFade, 0.0, 1.0);
		vec3 col = mix(vec3(1.0), vec3(1.75), core);
		return vec4(col, alpha);
	}
	if (shape == 6) {
		// Charred impact scorch decal with radial crackle.
		float angle = atan(centered.y, centered.x);
		float n = fbmNoise(vec2(angle * 2.2, r * 3.5) + vec2(3.1, 1.7));
		float edge = smoothstep(1.0, 0.28, r + (n - 0.5) * 0.26);
		float center = smoothstep(0.42, 0.0, r);
		float val = mix(0.28, 0.08, center);
		return vec4(vec3(val), edge);
	}
	if (shape == 7) {
		// High-voltage jagged lightning bolt core.
		float across = abs(uv.y * 2.0 - 1.0);
		float core = exp(-across * across * 16.0);
		float halo = smoothstep(1.0, 0.0, across) * 0.45;
		float alpha = clamp(core + halo, 0.0, 1.0);
		vec3 col = mix(vec3(0.95), vec3(2.1), core);
		return vec4(col, alpha);
	}
	return vec4(1.0);
}

void main()
{
	if (mode.x == 0) {
		// Studio backdrop gradient with subtle vignette.
		float t = clamp(vTexCoord.y, 0.0, 1.0);
		vec3 grad = mix(params[0].rgb, params[1].rgb, t);
		vec2 d = vTexCoord * 2.0 - 1.0;
		float vig = 1.0 - dot(d, d) * 0.12;
		outColor = vec4(max(vec3(0.0), grad * vig), 1.0);
		return;
	}

	vec3 n = normalize(vNormal);
	vec3 viewDir = normalize(eye.xyz - vPosition);

	if (mode.x == 1) {
		// Lit 3D studio stage floor / impact wall / pedestal.
		vec3 base = vColor.rgb;
		float distFromOrigin = length(vPosition.xy);
		float fogRadius = max(128.0, params[1].z);
		float edgeFade = 1.0 - smoothstep(fogRadius * 0.48, fogRadius, distFromOrigin);

		if ((mode.z & 2) != 0) {
			float minorStep = max(4.0, params[0].w);
			float majorStep = minorStep * 4.0;
			vec2 coord = abs(n.z) > 0.5 ? vPosition.xy : vec2(vPosition.x, vPosition.z);
			vec2 gMinor = abs(fract(coord / minorStep - 0.5) - 0.5) / max(fwidth(coord / minorStep), vec2(0.001));
			vec2 gMajor = abs(fract(coord / majorStep - 0.5) - 0.5) / max(fwidth(coord / majorStep), vec2(0.001));
			float minorLine = 1.0 - min(min(gMinor.x, gMinor.y), 1.0);
			float majorLine = 1.0 - min(min(gMajor.x, gMajor.y), 1.0);
			// Highlight X (reddish) and Y (greenish) origin axes lightly on the floor.
			float axisX = abs(n.z) > 0.5 ? (1.0 - smoothstep(0.0, max(1.2, fwidth(vPosition.y) * 1.6), abs(vPosition.y))) : 0.0;
			float axisY = abs(n.z) > 0.5 ? (1.0 - smoothstep(0.0, max(1.2, fwidth(vPosition.x) * 1.6), abs(vPosition.x))) : 0.0;
			base = mix(base, base + vec3(0.055, 0.06, 0.07), minorLine * params[1].x);
			base = mix(base, base + vec3(0.11, 0.12, 0.14), majorLine * params[1].y);
			base = mix(base, vec3(0.62, 0.24, 0.20), axisX * 0.55);
			base = mix(base, vec3(0.22, 0.56, 0.28), axisY * 0.55);
		}

		// Soft overhead studio key + real-time FX point lights.
		vec3 keyDir = normalize(vec3(0.45, -0.35, 0.82));
		float ndl = max(dot(n, keyDir), 0.0);
		vec3 lit = base * (params[0].rgb + vec3(0.32) * ndl);
		vec3 fxLight = accumulateFxLights(vPosition, n, viewDir, 28.0, 0.35);
		lit += base * fxLight * 2.4 + fxLight * 0.28;

		// Blend floor perimeter smoothly into bottom studio backdrop colour (params[2].rgb).
		vec3 finalCol = mix(params[2].rgb, lit, clamp(edgeFade, 0.0, 1.0));
		outColor = vec4(finalCol, vColor.a * clamp(edgeFade + 0.05, 0.0, 1.0));
		return;
	}

	if (mode.x == 2) {
		// Lit 3D FX model / debris chunk.
		vec4 albedo = mode.y == 0 ? texture(tex0, vTexCoord) : vec4(1.0);
		vec3 base = albedo.rgb * vColor.rgb;
		vec3 keyDir = normalize(vec3(0.5, -0.4, 0.76));
		float ndl = max(dot(n, keyDir), 0.0);
		float rim = pow(1.0 - max(dot(n, viewDir), 0.0), 3.0) * 0.22;
		vec3 fxLight = accumulateFxLights(vPosition, n, viewDir, 32.0, 0.45);
		vec3 lit = base * (vec3(0.28, 0.30, 0.34) + vec3(0.72) * ndl) + vec3(rim) + base * fxLight * 1.5;
		outColor = vec4(lit, albedo.a * vColor.a);
		return;
	}

	// mode.x == 3: FX primitives (particles, beams, trails, decals, electricity).
	vec4 sampleCol = mode.y == 0 ? texture(tex0, vTexCoord) : proceduralFxSample(mode.y, vTexCoord);
	vec4 finalCol = sampleCol * vColor;
	if ((mode.z & 1) != 0 && finalCol.a < 0.015) {
		discard;
	}
	if ((mode.z & 4) != 0) {
		// Additive premultiplication by alpha so fade envelopes smoothly darken additive glows.
		finalCol.rgb *= finalCol.a;
	}
	outColor = finalCol;
}
