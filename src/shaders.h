const char* vertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;

out vec3 LocalPos;
out vec3 LocalNormal;
out vec3 WorldPos;
out vec3 WorldNormal;
out float vLogZ;

uniform mat4 uTransform;
uniform mat4 uView;
uniform mat4 uProjection;
uniform float uFarPlane;

void main() {
	LocalPos = aPos;
	LocalNormal = aNormal;

	vec4 worldPosition = uTransform * vec4(aPos, 1.0);
	WorldPos = worldPosition.xyz;
	WorldNormal = mat3(transpose(inverse(uTransform))) * aNormal;

	gl_Position = uProjection * uView * worldPosition;

	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	gl_Position.z = log2(max(1e-6, 1.0 + gl_Position.w)) * Fcoef - 1.0;
	vLogZ = 1.0 + gl_Position.w;
}
)";

const char* fragmentShaderSource = R"(
#version 330 core
in vec3 LocalPos;
in vec3 LocalNormal;
in vec3 WorldPos;
in vec3 WorldNormal;
in float vLogZ;

out vec4 FragColor;

uniform sampler2D uTerrainTex;
uniform float uTexScale;
uniform vec3 uSunPos;
uniform float uFarPlane;

void main() {

	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	gl_FragDepth = log2(vLogZ) * (Fcoef * 0.5);

	vec3 lNorm = normalize(LocalNormal);
	vec3 blend = pow(abs(lNorm), vec3(4.0));
	blend /= (blend.x + blend.y + blend.z);

	vec3 xProj = texture(uTerrainTex, LocalPos.yz * uTexScale).rgb;
	vec3 yProj = texture(uTerrainTex, LocalPos.xz * uTexScale).rgb;
	vec3 zProj = texture(uTerrainTex, LocalPos.xy * uTexScale).rgb;

	vec3 albedo = xProj * blend.x + yProj * blend.y + zProj * blend.z;

	vec3 wNorm = normalize(WorldNormal);
	vec3 lightDir = normalize(uSunPos - WorldPos);
	float diff = max(dot(wNorm, lightDir), 0.12);

	FragColor = vec4(albedo * diff, 1.0);
}
)";

const char* trailVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in float aAlpha;

out float vAlpha;
out float vLogZ;

uniform mat4 uView;
uniform mat4 uProjection;
uniform float uFarPlane;

void main() {
	vAlpha = aAlpha;
	gl_Position = uProjection * uView * vec4(aPos, 1.0);

	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	gl_Position.z = log2(max(1e-6, 1.0 + gl_Position.w)) * Fcoef - 1.0;
	vLogZ = 1.0 + gl_Position.w;
}
)";

const char* trailFragmentShaderSource = R"(
#version 330 core
in float vAlpha;
in float vLogZ;
out vec4 FragColor;

uniform vec3 uTrailColor;
uniform float uFarPlane;

void main() {
	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	gl_FragDepth = log2(vLogZ) * (Fcoef * 0.5);

	FragColor = vec4(uTrailColor, vAlpha * 0.75);
}
)";

const char* atmoVertexShaderSource = R"(
#version 330 core
out vec2 vUV;

void main() {
	vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	vUV = pos;
	gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* atmoFragmentShaderSource = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uDepthTex;
uniform mat4 uInvProjection;
uniform mat4 uInvView;
uniform vec3 uCameraPos;
uniform float uFarPlane;

uniform vec3 uPlanetCenter;
uniform float uPlanetRadius;
uniform float uAtmoRadius;
uniform vec3 uSunPos;
uniform vec3 uBetaRayleigh;

uniform float uTime;
uniform float uCloudCoverage;
uniform float uCloudHeight;
uniform float uCloudThickness;
uniform float uCloudSwirl;
uniform vec3 uCloudColor;

const float PI = 3.14159265359;

float screenHash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

vec2 intersectSphere(vec3 ro, vec3 rd, vec3 center, float radius) {
	vec3 oc = ro - center;
	float b = dot(oc, rd);
	float c = dot(oc, oc) - radius * radius;
	float h = b * b - c;
	if (h < 0.0) return vec2(-1.0);
	h = sqrt(h);
	return vec2(-b - h, -b + h);
}

vec3 getWorldPosFromDepth(vec2 uv, float logDepth) {
	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	float linearW = pow(2.0, logDepth / (Fcoef * 0.5)) - 1.0;

	vec4 ndc = vec4(uv * 2.0 - 1.0, -1.0, 1.0);
	vec4 viewRay = uInvProjection * ndc;
	vec3 viewPos = vec3(viewRay.xy * linearW, -linearW);

	return (uInvView * vec4(viewPos, 1.0)).xyz;
}

float rayleighPhase(float cosTheta) {
	return 0.0596831 * (1.0 + cosTheta * cosTheta);
}

float miePhase(float cosTheta, float g) {
	float g2 = g * g;
	return 0.1193662 * ((1.0 - g2) * (1.0 + cosTheta * cosTheta)) /
	((2.0 + g2) * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.0001), 1.5));
}

float hash31(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.yzx + 33.33);
	return fract((p.x + p.y) * p.z);
}

float noise3D(vec3 p) {
	vec3 i = floor(p);
	vec3 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);

	return mix(
	mix(mix(hash31(i), hash31(i + vec3(1,0,0)), f.x),
	mix(hash31(i + vec3(0,1,0)), hash31(i + vec3(1,1,0)), f.x), f.y),
	mix(mix(hash31(i + vec3(0,0,1)), hash31(i + vec3(1,0,1)), f.x),
	mix(hash31(i + vec3(0,1,1)), hash31(i + vec3(1,1,1)), f.x), f.y),
	f.z
	);
}

float cloudFBM(vec3 p) {
	float val = 0.5 * noise3D(p);
	p = p * 2.03 + vec3(17.1, 31.7, 11.3);
	val += 0.25 * noise3D(p);
	p = p * 2.03 + vec3(17.1, 31.7, 11.3);
	val += 0.125 * noise3D(p);
	return val * 1.1428;
}

float sampleCloudDensity(vec3 samplePos, float normH, vec3 windOffset) {
	float hMin = uCloudHeight;
	float hMax = min(uCloudHeight + uCloudThickness, 0.95);
	if (normH <= hMin || normH >= hMax) return 0.0;

	float mid = (hMin + hMax) * 0.5;
	float halfBand = (hMax - hMin) * 0.5;
	float bandProfile = 1.0 - smoothstep(halfBand * 0.35, halfBand, abs(normH - mid));

	vec3 localDir = normalize(samplePos - uPlanetCenter);
	vec3 cumulusCoord = localDir * 6.5 + windOffset;

	float n = 0.0;
	if (uCloudSwirl > 0.01) {
		vec3 swirlWarp = vec3(cloudFBM(localDir * 5.0 + windOffset * 1.5)) * 0.35;
		vec3 bandCoord = vec3(localDir.x * 0.6, localDir.y * 8.0, localDir.z * 0.6) + swirlWarp + windOffset * 1.8;
		n = cloudFBM(mix(cumulusCoord, bandCoord, uCloudSwirl));
		float stripe = 0.5 + 0.5 * sin(localDir.y * 22.0 + swirlWarp.x * 8.0);
		n = mix(n, mix(n, stripe, 0.55), uCloudSwirl);
	} else {
		n = cloudFBM(cumulusCoord);
	}

	float threshold = mix(0.75, 0.15, uCloudCoverage);
	float densityScale = mix(3.5, 14.0, uCloudCoverage);
	return max(n - threshold, 0.0) * densityScale * bandProfile;
}

vec2 opticalDepthToSun(vec3 pos, vec3 sunDir, float atmoThickness) {
	vec2 hit = intersectSphere(pos, sunDir, uPlanetCenter, uAtmoRadius);
	float stepLen = hit.y * 0.5;
	vec2 optDepth = vec2(0.0);

	for (int i = 0; i < 2; ++i) {
		vec3 p = pos + sunDir * ((float(i) + 0.5) * stepLen);
		float h = max(length(p - uPlanetCenter) - uPlanetRadius, 0.0) / atmoThickness;
		optDepth += vec2(exp(-h * 5.5), exp(-h * 12.0)) * stepLen;
	}
	return optDepth;
}

void marchCloudSegment(
float segStart, float segEnd, int steps, float jitter,
vec3 rayDir, vec3 sunDirection, float atmoThickness,
vec3 windOffset, float phaseM,
inout vec3 totalClouds, inout float cloudTransmittance
) {
	if (segEnd <= segStart || cloudTransmittance <= 0.04) return;

	float invThickness = 1.0 / atmoThickness;
	float cStep = (segEnd - segStart) / float(steps);

	for (int i = 0; i < steps; ++i) {
		if (cloudTransmittance <= 0.04) break;

		vec3 cPos = uCameraPos + rayDir * (segStart + (float(i) + jitter) * cStep);
		float h = max(length(cPos - uPlanetCenter) - uPlanetRadius, 0.0) * invThickness;

		float cloudDensity = sampleCloudDensity(cPos, h, windOffset);
		if (cloudDensity > 0.001) {
			vec2 planetShadow = intersectSphere(cPos, sunDirection, uPlanetCenter, uPlanetRadius * 0.96);
			float inShadow = (planetShadow.x > 0.0) ? 0.08 : 1.0;

			float selfShadow = 1.0;
			if (cloudDensity > 0.06) {
				vec3 sunSamplePos = cPos + sunDirection * (atmoThickness * 0.06);
				float sunSampleH = max(length(sunSamplePos - uPlanetCenter) - uPlanetRadius, 0.0) * invThickness;
				float sunDensity = sampleCloudDensity(sunSamplePos, sunSampleH, windOffset);
				selfShadow = exp(-sunDensity * 1.6);
			}

			vec3 shadowTint = uCloudColor * vec3(0.45, 0.55, 0.72);
			vec3 litTint    = uCloudColor * vec3(1.18, 1.15, 1.10);
			vec3 cloudLight = mix(shadowTint, litTint, selfShadow) * inShadow * (0.65 + 0.35 * phaseM);

			float stepExtinction = exp(-cloudDensity * (cStep * invThickness) * 28.0);
			totalClouds += cloudTransmittance * cloudLight * (1.0 - stepExtinction);
			cloudTransmittance *= stepExtinction;
		}
	}
}

void main() {
	vec4 ndc = vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
	vec4 viewRay = uInvProjection * ndc;
	vec3 rayDir = normalize((uInvView * vec4(viewRay.xy, -1.0, 0.0)).xyz);

	vec2 hit = intersectSphere(uCameraPos, rayDir, uPlanetCenter, uAtmoRadius);
	if (hit.y <= 0.0) discard;

	float tStart = max(hit.x, 0.0);
	float tEnd = hit.y;

	float sceneDepth = texture(uDepthTex, vUV).r;
	bool hitTerrain = (sceneDepth < 1.0);
	vec3 terrainPos = vec3(0.0);
	if (hitTerrain) {
		terrainPos = getWorldPosFromDepth(vUV, sceneDepth);
		tEnd = min(tEnd, length(terrainPos - uCameraPos));
	}

	if (tEnd <= tStart) discard;

	float atmoThickness = uAtmoRadius - uPlanetRadius;
	float invThickness = 1.0 / atmoThickness;

	vec3 betaRayleigh = uBetaRayleigh * 0.14 * invThickness;
	vec3 betaMie      = vec3(0.84 * invThickness);

	vec3 sunDirection = normalize(uSunPos - uPlanetCenter);
	float cosTheta = dot(rayDir, sunDirection);
	float phaseR = rayleighPhase(cosTheta);
	float phaseM = miePhase(cosTheta, 0.78);

	const int STEPS = 10;
	float stepSize = (tEnd - tStart) * (1.0 / float(STEPS));
	float jitter = screenHash(gl_FragCoord.xy);

	vec3 totalRayleigh = vec3(0.0);
	vec3 totalMie = vec3(0.0);
	vec2 viewOptDepth = vec2(0.0);
	vec3 windOffset = vec3(uTime * 0.015, 0.0, uTime * 0.008);

	for (int i = 0; i < STEPS; ++i) {
		vec3 samplePos = uCameraPos + rayDir * (tStart + (float(i) + jitter) * stepSize);
		float h = max(length(samplePos - uPlanetCenter) - uPlanetRadius, 0.0) * invThickness;

		float densityR = exp(-h * 5.5) * stepSize;
		float densityM = exp(-h * 12.0) * stepSize;
		viewOptDepth += vec2(densityR, densityM);

		vec2 planetShadow = intersectSphere(samplePos, sunDirection, uPlanetCenter, uPlanetRadius * 0.96);
		if (planetShadow.x > 0.0) continue;

		vec2 sunOptDepth = opticalDepthToSun(samplePos, sunDirection, atmoThickness);
		vec3 transmittance = exp(-(
		betaRayleigh * (viewOptDepth.x + sunOptDepth.x) +
		betaMie * 1.1 * (viewOptDepth.y + sunOptDepth.y)
		));

		totalRayleigh += densityR * transmittance;
		totalMie      += densityM * transmittance;
	}

	vec3 totalClouds = vec3(0.0);
	float cloudTransmittance = 1.0;

	if (uCloudCoverage > 0.001) {
		float cInnerR = uPlanetRadius + uCloudHeight * atmoThickness;
		float cOuterR = uPlanetRadius + min(uCloudHeight + uCloudThickness, 0.95) * atmoThickness;

		vec2 hitOuter = intersectSphere(uCameraPos, rayDir, uPlanetCenter, cOuterR);
		vec2 hitInner = intersectSphere(uCameraPos, rayDir, uPlanetCenter, cInnerR);

		if (hitOuter.y > 0.0) {
			float cStart = max(hitOuter.x, tStart);
			float cEnd   = min(hitOuter.y, tEnd);

			if (hitInner.y > 0.0 && hitInner.x < hitInner.y) {
				float seg1End = min(cEnd, max(hitInner.x, cStart));
				marchCloudSegment(
				cStart, seg1End, 6, jitter,
				rayDir, sunDirection, atmoThickness,
				windOffset, phaseM, totalClouds, cloudTransmittance
				);

				if (!hitTerrain && cloudTransmittance > 0.04) {
					float seg2Start = max(cStart, hitInner.y);
					marchCloudSegment(
					seg2Start, cEnd, 6, jitter,
					rayDir, sunDirection, atmoThickness,
					windOffset, phaseM, totalClouds, cloudTransmittance
					);
				}
			} else {
				marchCloudSegment(
				cStart, cEnd, 8, jitter,
				rayDir, sunDirection, atmoThickness,
				windOffset, phaseM, totalClouds, cloudTransmittance
				);
			}
		}
	}
	float shadowDarken = 0.0;
	if (hitTerrain && uCloudCoverage > 0.001 && length(terrainPos - uPlanetCenter) < uAtmoRadius) {
		float cloudMidRadius = uPlanetRadius + (uCloudHeight + uCloudThickness * 0.5) * atmoThickness;
		vec2 cloudHit = intersectSphere(terrainPos, sunDirection, uPlanetCenter, cloudMidRadius);
		if (cloudHit.y > 0.0) {
			vec3 shadowPoint = terrainPos + sunDirection * cloudHit.y;
			float shadowH = (length(shadowPoint - uPlanetCenter) - uPlanetRadius) / atmoThickness;
			float overheadCloud = sampleCloudDensity(shadowPoint, shadowH, windOffset);
			shadowDarken = clamp(overheadCloud * 0.65, 0.0, 0.65);
		}
	}
	vec3 scatterColor = 18.0 * (totalRayleigh * betaRayleigh * phaseR + totalMie * betaMie * phaseM);
	scatterColor = 1.0 - exp(-(scatterColor * cloudTransmittance + totalClouds) * 1.25);
	float skyAlpha = clamp(max(scatterColor.r, max(scatterColor.g, scatterColor.b)) * 1.5, 0.0, 1.0);
	float cloudAlpha = 1.0 - cloudTransmittance;
	float finalAlpha = clamp(max(max(skyAlpha, cloudAlpha), shadowDarken), 0.0, 1.0);
	vec3 finalRGB = mix(scatterColor, vec3(0.01, 0.02, 0.04), shadowDarken * (1.0 - cloudAlpha));
	FragColor = vec4(clamp(finalRGB, 0.0, 1.0), finalAlpha);
}
)";

const char* sunVertexShaderSource = R"(
#version 330 core
out vec2 vUV;
void main() {
	vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	vUV = pos;
	gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* sunFragmentShaderSource = R"(
#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uDepthTex;
uniform mat4 uInvProjection;
uniform mat4 uInvView;
uniform mat4 uViewProjection;
uniform float uFarPlane;
uniform vec3 uCameraPos;
uniform vec3 uSunPos;
uniform float uSunRadius;
uniform float uAspectRatio;
uniform float uTime;
vec2 intersectSphere(vec3 ro, vec3 rd, vec3 center, float radius) {
	vec3 oc = ro - center;
	float b = dot(oc, rd);
	float c = dot(oc, oc) - radius * radius;
	float h = b * b - c;
	if (h < 0.0) return vec2(-1.0);
	h = sqrt(h);
	return vec2(-b - h, -b + h);
}

vec3 getWorldPosFromDepth(vec2 uv, float logDepth) {
	float Fcoef = 2.0 / log2(uFarPlane + 1.0);
	float linearW = pow(2.0, logDepth / (Fcoef * 0.5)) - 1.0;
	vec4 ndc = vec4(uv * 2.0 - 1.0, -1.0, 1.0);
	vec4 viewRay = uInvProjection * ndc;
	vec3 viewPos = vec3(viewRay.xy * linearW, -linearW);
	return (uInvView * vec4(viewPos, 1.0)).xyz;
}
vec3 computeLensFlare(vec2 uv, vec2 sunUV, float sunVisible) {
	if (sunVisible <= 0.001) return vec3(0.0);
	vec2 p = (uv - 0.5) * vec2(uAspectRatio, 1.0);
	vec2 s = (sunUV - 0.5) * vec2(uAspectRatio, 1.0);
	vec2 diff = p - s;
	float dist = length(diff);
	float angle = atan(diff.y, diff.x) + uTime * 0.03;
	float rays = pow(abs(cos(angle * 3.0)), 18.0) * 0.45
	+ pow(abs(cos(angle * 6.0 + 0.5)), 24.0) * 0.25;
	float starburst = rays * exp(-dist * 5.5);
	float anamorphic = exp(-abs(diff.y) * 45.0) * exp(-abs(diff.x) * 3.5) * 0.45;
	vec3 ghosts = vec3(0.0);
	float ghostOffsets[4] = float[](-0.45, -0.95, 0.4, -1.45);
	float ghostSizes[4]   = float[](0.04,  0.07,  0.025, 0.11);
	vec3 ghostColors[4]   = vec3[](
	vec3(0.35, 0.65, 1.00),
	vec3(1.00, 0.60, 0.25),
	vec3(0.45, 1.00, 0.65),
	vec3(0.75, 0.45, 1.00)
	);
	for (int i = 0; i < 4; ++i) {
		vec2 gPos = s * ghostOffsets[i];
		float d = length(p - gPos);
		float ring = smoothstep(ghostSizes[i], ghostSizes[i] * 0.82, d)
		- smoothstep(ghostSizes[i] * 0.82, ghostSizes[i] * 0.45, d) * 0.65;
		ghosts += ring * ghostColors[i] * 0.28;
	}
	float edgeFade = clamp(1.25 - length(sunUV - 0.5) * 1.4, 0.0, 1.0);
	vec3 flareColor = (vec3(1.0, 0.85, 0.6) * (starburst + anamorphic) + ghosts) * edgeFade * sunVisible;
	return flareColor;
}
void main() {
	vec4 ndc = vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
	vec4 viewRay = uInvProjection * ndc;
	viewRay = vec4(viewRay.xy, -1.0, 0.0);
	vec3 rayDir = normalize((uInvView * viewRay).xyz);

	float sceneDepth = texture(uDepthTex, vUV).r;
	float maxDist = 1e9;
	if (sceneDepth < 1.0) {
		maxDist = length(getWorldPosFromDepth(vUV, sceneDepth) - uCameraPos);
	}
	vec3 toSun = uSunPos - uCameraPos;
	float distToSunCenter = length(toSun);
	vec3 dirToSun = toSun / max(distToSunCenter, 0.001);
	vec3 sunColor = vec3(0.0);
	vec2 hit = intersectSphere(uCameraPos, rayDir, uSunPos, uSunRadius);
	if (hit.x > 0.0 && hit.x < maxDist) {
		vec3 hitPos = uCameraPos + rayDir * hit.x;
		vec3 norm = normalize(hitPos - uSunPos);
		float limb = clamp(dot(norm, -rayDir), 0.0, 1.0);
		vec3 coreTint = mix(vec3(1.0, 0.45, 0.08), vec3(1.4, 1.32, 1.15), pow(limb, 0.45));
		sunColor += coreTint * 2.2;
	}
	float closestApproach = length(cross(rayDir, toSun));
	if (dot(rayDir, dirToSun) > 0.0 && distToSunCenter < maxDist + uSunRadius) {
		float normDist = closestApproach / uSunRadius;
		float corona = exp(-max(normDist - 0.85, 0.0) * 2.8) * 0.85
		+ exp(-max(normDist - 0.95, 0.0) * 0.75) * 0.25;
		sunColor += vec3(1.0, 0.72, 0.35) * corona;
	}
	vec4 sunClip = uViewProjection * vec4(uSunPos, 1.0);
	vec3 flareColor = vec3(0.0);
	if (sunClip.w > 0.0) {
		vec2 sunUV = (sunClip.xy / sunClip.w) * 0.5 + 0.5;
		float sunVisible = 1.0;
		if (sunUV.x >= 0.0 && sunUV.x <= 1.0 && sunUV.y >= 0.0 && sunUV.y <= 1.0) {
			float occluderDepth = texture(uDepthTex, sunUV).r;
			if (occluderDepth < 1.0) {
				float occluderDist = length(getWorldPosFromDepth(sunUV, occluderDepth) - uCameraPos);
				if (occluderDist < distToSunCenter - uSunRadius * 0.5) {
					sunVisible = 0.0;
				}
			}
		}
		flareColor = computeLensFlare(vUV, sunUV, sunVisible);
	}
	vec3 finalColor = sunColor + flareColor;
	if (length(finalColor) < 0.001) discard;
	FragColor = vec4(finalColor, 1.0);
}
)";