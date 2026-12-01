$input v_worldPos, v_normal, v_texcoord0, v_shadowCoord, v_shadowCoordFar, v_localPos

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);
SAMPLER2D(s_texNormal, 1);
SAMPLER2D(s_texOrm, 2);      // R = AO, G = Roughness, B = Metallic
SAMPLER2D(s_shadowMap, 3);
SAMPLER2D(s_texEmissive, 4);
SAMPLER2D(s_texDetail, 5);
SAMPLER2D(s_envMap, 6);

uniform vec4 u_lightDir;        // xyz = normalized vector toward sun
uniform vec4 u_lightColor;      // rgb = sun linear tint, w = sunIntensity
uniform vec4 u_ambientColor;    // rgb = hemisphere ambient color
uniform vec4 u_cameraPos;       // xyz = camera world pos
uniform vec4 u_baseColorFactor; // rgba
uniform vec4 u_materialParams;  // x = metallicFactor, y = roughnessFactor, z = emissive, w = texFlags (1=nrm, 2=orm)
uniform vec4 u_emissiveParams;  // rgb = emissiveFactor, w = hasEmissiveTexture
uniform vec4 u_alphaParams;     // x = alphaMode (1=mask, 2=blend), y = alphaCutoff
uniform vec4 u_fogColor;        // rgb = fog color, w = fogDensity
uniform vec4 u_postParams;      // x = 1.0 inline ACES+sRGB (preview), >=2.0 HDR output, y = bloom, z = thermalMode, w = timeSec
uniform vec4 u_shadowParams;    // x = homogeneousDepth, y = texelSize, z = originBottomLeft, w = shadowsEnabled
uniform vec4 u_cascadeParams;   // x = split distance, y = blend width, z = far cascade enabled, w = unused
uniform vec4 u_envParams;       // x = HDR environment enabled, y = intensity, z,w = unused
uniform vec4 u_flashlightPos;   // xyz = pos, w = intensity (0=off)
uniform vec4 u_flashlightDir;   // xyz = dir, w = cosOuter
uniform vec4 u_dynLightPos[16];  // xyz = pos, w = radius (0=off)
uniform vec4 u_dynLightColor[16];// rgb = color, w = intensity
uniform vec4 u_skyZenith;       // rgb = zenith sky linear color, w = cloudDensity
uniform vec4 u_skyHorizon;      // rgb = horizon sky linear color, w = haze

#define PI 3.14159265359

float IgnNoise(vec2 screenPos)
{
    return fract(52.9829189 * fract(0.06711056 * screenPos.x + 0.00583715 * screenPos.y));
}

float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float denom = (NdotH * NdotH) * (a2 - 1.0) + 1.0;
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3_splat(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 EvalPbrLight(
    vec3 N, vec3 V, vec3 L,
    vec3 lightCol,
    vec3 albedo, vec3 F0,
    float roughness, float metallic)
{
    vec3 H = normalize(V + L);
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0001) return vec3_splat(0.0);

    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float NDF = DistributionGGX(NdotH, roughness);
    float G   = GeometrySmith(NdotV, NdotL, roughness);
    vec3  F   = FresnelSchlick(HdotV, F0);

    vec3 kS = F;
    vec3 kD = (vec3_splat(1.0) - kS) * (1.0 - metallic);
    vec3 spec = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);

    return (kD * albedo / PI + spec) * lightCol * NdotL;
}

vec3 PerturbNormal(vec3 N, vec3 p, vec2 uv)
{
    vec3 nrmSample = texture2D(s_texNormal, uv).xyz * 2.0 - 1.0;
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    // Guard degenerate/mirrored UV charts (eliminates black triangles on skinned armor)
    float maxTB = max(dot(T, T), dot(B, B));
    if (maxTB < 1e-8) {
        return N;
    }
    float invmax = inversesqrt(maxTB);
    vec3 TN = T * invmax;
    vec3 BN = B * invmax;
    return normalize(TN * nrmSample.x + BN * nrmSample.y + N * max(nrmSample.z, 0.08));
}

float SampleShadowPcf(vec4 shadowCoord, float NdotL, vec3 worldPos, float texelSize, bool isFar)
{
    if (u_shadowParams.w < 0.5) return 1.0;
    vec3 proj = shadowCoord.xyz / max(shadowCoord.w, 0.0001);
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (u_shadowParams.z < 0.5) {
        uv.y = 1.0 - uv.y;
    }
    // Near cascade occupies the lower half of the atlas; far the upper half.
    uv.y *= 0.5;
    if (isFar) {
        uv.y += 0.5;
    }
    float z = proj.z;
    if (u_shadowParams.x > 0.5) {
        z = z * 0.5 + 0.5;
    }
    if (uv.x < 0.01 || uv.x > 0.99 || uv.y < 0.01 || uv.y > 0.99 || z <= 0.0 || z >= 1.0) {
        return 1.0;
    }

    float slopeBias = max(0.0022 * (1.0 - NdotL), 0.00065);
    float cmpZ = z - slopeBias;
    float radius = texelSize * 1.75;

    float angle = IgnNoise(worldPos.xz * 73.0 + vec2(worldPos.y * 41.0, -worldPos.z * 29.0)) * 6.2831853;
    float ca = cos(angle);
    float sa = sin(angle);

    // 6-tap rotated hexagonal Poisson disk + IGN rotation gives soft penumbrae at half
    // the texture bandwidth of 12-tap PCF.
    float lit = 0.0;
    vec2 p0 = vec2( 0.000,  0.520);
    vec2 p1 = vec2( 0.450,  0.260);
    vec2 p2 = vec2( 0.450, -0.260);
    vec2 p3 = vec2( 0.000, -0.860);
    vec2 p4 = vec2(-0.745, -0.430);
    vec2 p5 = vec2(-0.745,  0.430);

    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p0.x * ca - p0.y * sa, p0.x * sa + p0.y * ca) * radius).r) ? 1.0 : 0.0;
    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p1.x * ca - p1.y * sa, p1.x * sa + p1.y * ca) * radius).r) ? 1.0 : 0.0;
    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p2.x * ca - p2.y * sa, p2.x * sa + p2.y * ca) * radius).r) ? 1.0 : 0.0;
    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p3.x * ca - p3.y * sa, p3.x * sa + p3.y * ca) * radius).r) ? 1.0 : 0.0;
    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p4.x * ca - p4.y * sa, p4.x * sa + p4.y * ca) * radius).r) ? 1.0 : 0.0;
    lit += (cmpZ <= texture2D(s_shadowMap, uv + vec2(p5.x * ca - p5.y * sa, p5.x * sa + p5.y * ca) * radius).r) ? 1.0 : 0.0;

    return lit / 6.0;
}

vec3 EvalEnvSpecular(vec3 R, vec3 sunDir, vec3 sunCol, vec3 skyZen, vec3 skyHor, vec3 groundCol, float roughness)
{
    float elev = clamp(R.y, -1.0, 1.0);
    vec3 skyEnv = mix(skyHor * 1.10, skyZen * 1.25, smoothstep(0.0, 0.70, max(elev, 0.0)));
    vec3 envDir = mix(groundCol * 0.70, skyEnv, smoothstep(-0.18, 0.14, elev));
    float specPow = mix(96.0, 4.0, roughness * roughness);
    float rSun = pow(max(dot(R, sunDir), 0.0), specPow);
    float glintEnergy = mix(0.60, 0.05, roughness);
    return envDir + sunCol * (rSun * glintEnergy);
}

// World-space triplanar detail for materials that ship with no base color map.
vec3 TriplanarDetail(vec3 worldPos, vec3 N, float scale) {
    vec3 w = pow(abs(N), vec3_splat(4.0));
    w /= max(dot(w, vec3_splat(1.0)), 0.0001);
    vec3 cx = texture2D(s_texDetail, worldPos.zy * scale).rgb;
    vec3 cy = texture2D(s_texDetail, worldPos.xz * scale).rgb;
    vec3 cz = texture2D(s_texDetail, worldPos.xy * scale).rgb;
    return cx * w.x + cy * w.y + cz * w.z;
}

// Equirectangular HDRI lookup for image-based lighting.
vec2 EquirectUv(vec3 dir) {
    return vec2(
        atan2(dir.z, dir.x) * 0.15915494 + 0.5,
        asin(clamp(dir.y, -1.0, 1.0)) * 0.31830989 + 0.5);
}

vec3 AcesToneMap(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec4 texBase = texture2D(s_texColor, v_texcoord0);
    float alpha = texBase.a * u_baseColorFactor.a;
    // glTF alpha modes: MASK clips at the authored cutoff, BLEND keeps the
    // interpolated alpha (the render state enables alpha blending for it).
    if (u_alphaParams.x > 0.5 && u_alphaParams.x < 1.5 && alpha < u_alphaParams.y) {
        discard;
    }
    if (alpha < 0.02) {
        discard;
    }

    vec3 albedo = pow(max(texBase.rgb, vec3_splat(0.0)), vec3_splat(2.2)) * u_baseColorFactor.rgb;
    float metallic = clamp(u_materialParams.x, 0.0, 1.0);
    float roughness = clamp(u_materialParams.y, 0.07, 0.98);
    float emissive = max(u_materialParams.z, 0.0);
    float texFlags = u_materialParams.w;
    bool hasNormal = (texFlags == 1.0 || texFlags > 2.5);
    bool hasOrm    = (texFlags >= 1.5);
    float ao = 1.0;

    if (hasOrm) {
        vec3 orm = texture2D(s_texOrm, v_texcoord0).rgb;
        ao        = clamp(orm.r, 0.28, 1.0);
        roughness = clamp(roughness * orm.g, 0.07, 0.98);
        metallic  = clamp(metallic  * orm.b, 0.0, 1.0);
    }

    vec3 geomN = normalize(v_normal);
    vec3 N = geomN;
    if (hasNormal) {
        N = PerturbNormal(geomN, v_worldPos, v_texcoord0);
    }

    // Weapon camo texture overlay (when u_alphaParams.w > 0.01) or world-space
    // concrete/panel detail for untextured blockout surfaces.
    if (u_alphaParams.w > 0.01) {
        vec2 camoUv = vec2(v_localPos.x + v_localPos.z * 0.65, v_localPos.y + v_localPos.z * 0.45) * u_alphaParams.w;
        vec3 camoTex = pow(max(texture2D(s_texDetail, camoUv).rgb, vec3_splat(0.0)), vec3_splat(2.2));
        float baseLuma = dot(pow(max(texBase.rgb, vec3_splat(0.0)), vec3_splat(2.2)), vec3_splat(0.333));
        vec3 camoFinish = camoTex * mix(0.58, 1.15, baseLuma) * u_baseColorFactor.rgb;
        albedo = albedo * 0.24 + camoFinish * 0.90;
    } else if (u_alphaParams.z < 0.5) {
        albedo *= vec3_splat(0.62) + TriplanarDetail(v_worldPos, geomN, 0.42) * 0.62;
    }

    vec3 toCam = u_cameraPos.xyz - v_worldPos;
    float camDist = length(toCam);
    vec3 V = (camDist > 0.0001) ? (toCam / camDist) : vec3(0.0, 1.0, 0.0);

    vec3 sunL = normalize(u_lightDir.xyz);
    vec3 sunCol = u_lightColor.rgb * u_lightColor.w;
    vec3 F0 = mix(vec3_splat(0.04), albedo, metallic);

    // 1. Key directional sun + IGN-dithered single-call cascade PCF shadow
    float NdotL = max(dot(N, sunL), 0.0);
    vec4 sc = v_shadowCoord;
    float pcfTexel = u_shadowParams.y;
    float useFar = 0.0;
    if (u_cascadeParams.z > 0.5) {
        float blend = smoothstep(
            u_cascadeParams.x - u_cascadeParams.y,
            u_cascadeParams.x + u_cascadeParams.y,
            camDist);
        float dither = IgnNoise(v_worldPos.xz * 47.0 + vec2(v_worldPos.y * 31.0, 17.0));
        if (blend > dither) {
            sc = v_shadowCoordFar;
            pcfTexel = u_shadowParams.y * 1.5;
            useFar = 1.0;
        }
    }
    float shadow = SampleShadowPcf(sc, NdotL, v_worldPos, pcfTexel, useFar > 0.5);
    vec3 Lo = EvalPbrLight(N, V, sunL, sunCol, albedo, F0, roughness, metallic) * shadow;

    // 2. Opposite sky fill + silhouette Fresnel separation
    vec3 skyZen = max(u_skyZenith.rgb, u_ambientColor.rgb * 0.95);
    vec3 skyHor = max(u_skyHorizon.rgb, u_ambientColor.rgb * 1.15);
    vec3 groundBounce = u_ambientColor.rgb * vec3(0.42, 0.39, 0.35);

    vec3 backFillDir = normalize(vec3(-sunL.x, 0.45, -sunL.z));
    vec3 backFillCol = skyHor * 0.24;
    Lo += EvalPbrLight(N, V, backFillDir, backFillCol, albedo, F0, roughness, metallic) * (0.45 + 0.55 * ao);

    float rimPow = pow(1.0 - max(dot(N, V), 0.0), 3.6);
    vec3 rimCol = mix(skyHor * 0.34, sunCol * 0.14, max(dot(N, sunL), 0.0));
    Lo += rimCol * rimPow * mix(0.10, 0.28, 1.0 - roughness) * ao;

    // 3. Up to 16 Simultaneous Dynamic Lights (early-out via active count in u_cascadeParams.w)
    int maxDynLights = int(u_cascadeParams.w + 0.5);
    for (int li = 0; li < 16; ++li) {
        if (li >= maxDynLights) break;
        float lRadius = u_dynLightPos[li].w;
        float lIntensity = u_dynLightColor[li].w;
        if (lRadius > 0.001 && lIntensity > 0.001) {
            vec3 dVec = u_dynLightPos[li].xyz - v_worldPos;
            float distSq = dot(dVec, dVec);
            float rSq = lRadius * lRadius;
            if (distSq < rSq) {
                float atten = 1.0 - (distSq / rSq);
                atten = (atten * atten) / (1.0 + distSq * 0.45);
                vec3 dL = normalize(dVec);
                Lo += EvalPbrLight(N, V, dL, u_dynLightColor[li].rgb * (lIntensity * atten), albedo, F0, roughness, metallic);
            }
        }
    }

    // 4. Tactical flashlight cone
    if (u_flashlightPos.w > 0.001) {
        vec3 fVec = u_flashlightPos.xyz - v_worldPos;
        float fDist = length(fVec);
        float maxRange = 28.0;
        if (fDist > 0.05 && fDist < maxRange) {
            vec3 fL = fVec / fDist;
            float coneDot = dot(-fL, normalize(u_flashlightDir.xyz));
            float outerCos = u_flashlightDir.w - 0.10;
            float spot = smoothstep(outerCos, u_flashlightDir.w, coneDot);
            if (spot > 0.001) {
                float dNorm = clamp(fDist / maxRange, 0.0, 1.0);
                float falloff = (1.0 - dNorm * dNorm) / (1.0 + fDist * fDist * 0.032);
                vec3 flashCol = vec3(3.6, 3.45, 3.15) * (spot * falloff * (u_flashlightPos.w * 0.35));
                Lo += EvalPbrLight(N, V, fL, flashCol, albedo, F0, roughness, metallic);
            }
        }
    }

    // 5. Analytic IBL (hemisphere irradiance + sky/horizon/sun specular reflection + floor contact AO)
    float hemi = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    float contactAo = mix(0.76, 1.0, smoothstep(0.0, 0.34, max(v_worldPos.y, 0.0)));
    float totalAo = ao * contactAo;

    vec3 irr = mix(groundBounce, u_ambientColor.rgb, hemi);
    vec3 R = reflect(-V, N);
    float NdotV = max(dot(N, V), 0.001);
    vec3 F_env = FresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kD_env = (vec3_splat(1.0) - F_env) * (1.0 - metallic);

    // Sample hardware mip-filtered CC0 HDR environment for smooth IBL reflections and diffuse bounce.
    vec3 envSpec = vec3_splat(0.0);
    if (u_envParams.x > 0.5) {
        vec2 envUv = EquirectUv(R);
        envSpec = texture2DLod(s_envMap, envUv, roughness * 4.5).rgb * u_envParams.y;
        irr = mix(irr, texture2DLod(s_envMap, EquirectUv(N), 5.0).rgb * u_envParams.y, 0.42);
    }
    vec3 diffuseIbl = irr * albedo * kD_env * 0.85 * totalAo;

    vec3 analyticEnv = EvalEnvSpecular(R, sunL, sunCol * 0.40, skyZen, skyHor, groundBounce, roughness);
    vec3 envSpecCol = mix(analyticEnv, envSpec, step(0.5, u_envParams.x) * 0.85);
    float specOcc = mix(0.28, 1.0, shadow) * totalAo;
    vec3 specIbl = envSpecCol * F_env * mix(0.88, 0.22, roughness) * specOcc;

    // Authored glTF emissive maps ( multiplies emissiveFactor ) plus the
    // gameplay tint emissive term used for highlights and pickups.
    vec3 emissiveTex = u_emissiveParams.w > 0.5
        ? texture2D(s_texEmissive, v_texcoord0).rgb
        : vec3_splat(1.0);
    vec3 emissiveColor = u_emissiveParams.rgb * emissiveTex + albedo * emissive;
    vec3 color = diffuseIbl + specIbl + Lo + emissiveColor;

    // 6. Thermal optic vision mode
    if (u_postParams.z > 0.5) {
        float lum = dot(color, vec3(0.299, 0.587, 0.114));
        float distFade = exp(-camDist * 0.012);
        vec3 coldColor = mix(vec3(0.04, 0.09, 0.24), vec3(0.16, 0.42, 0.72), clamp(lum * 1.35, 0.0, 1.0)) * distFade;
        float hotMask = clamp(emissive * 1.25, 0.0, 1.0);
        vec3 hotColor = mix(vec3(0.98, 0.48, 0.08), vec3(1.0, 0.96, 0.78), clamp(lum + 0.35, 0.0, 1.0));
        color = mix(coldColor, hotColor, smoothstep(0.08, 0.65, hotMask));
    } else if (u_fogColor.w > 0.0) {
        // Atmospheric perspective that respects distance without bleaching the scene.
        // Fog only builds up past 26 m and stays grounded (height falloff), so mid-range
        // cover and architecture keep their material detail and silhouette contrast.
        float fogDist = max(camDist - 26.0, 0.0);
        float heightFactor = exp(-max(v_worldPos.y - 0.5, 0.0) * 0.16);
        float fogAmount = 1.0 - exp(-fogDist * u_fogColor.w * (0.30 + 0.70 * heightFactor));
        fogAmount = clamp(fogAmount, 0.0, 0.68);
        float sunScatter = pow(max(dot(-V, sunL), 0.0), 8.0) * 0.16;
        vec3 scatterFog = u_fogColor.rgb + sunCol * sunScatter * 0.10;
        color = mix(color, scatterFog, fogAmount);
    }

    // Offscreen studio preview passes (< 1.5) output tone-mapped sRGB LDR directly
    if (u_postParams.x > 0.5 && u_postParams.x < 1.5) {
        color = AcesToneMap(color);
        color = pow(max(color, vec3_splat(0.0)), vec3_splat(1.0 / 2.2));
    }

    gl_FragColor = vec4(color, alpha);
}
