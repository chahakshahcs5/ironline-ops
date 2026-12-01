$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);
SAMPLER2D(s_texBloom, 1);
SAMPLER2D(s_sceneDepth, 2);

uniform vec4 u_postParams;  // x = acesEnabled, y = bloomStrength, z = thermalMode, w = timeSec
uniform vec4 u_postEffects; // x = vignetteStrength, y = damageFlash, z = stunWhiteout, w = lowHealthDesat
uniform vec4 u_postTexel;   // x = 1/W, y = 1/H, z = sharpenStrength, w = fxaaEnabled
uniform vec4 u_ssaoParams;  // x = enabled, y = strength, z = radius (UV), w = unused

vec3 AcesToneMapPost(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

vec3 ResolveTonemap(vec2 uv)
{
    vec3 hdr = texture2D(s_texColor, uv).rgb;
    vec3 bloom = texture2D(s_texBloom, uv).rgb;
    vec3 c = hdr + bloom * max(u_postParams.y, 0.0);
    if (u_postParams.x > 0.5) {
        return AcesToneMapPost(c);
    }
    return c / (c + vec3_splat(1.0));
}

float Luma(vec3 c)
{
    return dot(c, vec3(0.299, 0.587, 0.114));
}

// Screen-space ambient occlusion from the resolved scene depth using 4 screen-dithered
// rotated cardinal axes (8 depth taps total with 1 trig pair instead of 16 taps + 8 trig pairs).
float SampleSsao(vec2 uv, float depth)
{
    if (u_ssaoParams.x < 0.5 || depth >= 0.9998) return 1.0;
    float radius = u_ssaoParams.z;
    float threshold = 0.00035 + depth * 0.0018;
    vec2 pxCoord = uv / max(u_postTexel.xy, vec2_splat(1e-5));
    float jitterAngle = fract(52.9829189 * fract(dot(pxCoord, vec2(0.06711056, 0.00583715)))) * 1.5707963;
    float ca = cos(jitterAngle);
    float sa = sin(jitterAngle);
    float occlusion = 0.0;
    vec2 dirs[4];
    dirs[0] = vec2( ca,  sa);
    dirs[1] = vec2(-sa,  ca);
    dirs[2] = vec2(-ca, -sa);
    dirs[3] = vec2( sa, -ca);
    for (int i = 0; i < 4; ++i) {
        vec2 dir = dirs[i];
        float farD = texture2D(s_sceneDepth, uv + dir * radius).r;
        float nearD = texture2D(s_sceneDepth, uv + dir * radius * 0.45).r;
        occlusion += smoothstep(threshold, threshold * 6.0, farD - depth) * 1.30;
        occlusion += smoothstep(threshold, threshold * 5.0, nearD - depth) * 0.70;
    }
    return clamp(1.0 - occlusion * u_ssaoParams.y, 0.48, 1.0);
}

vec3 ApplyFxaaAndCas(vec2 uv, vec3 rgbM)
{
    vec2 tx = u_postTexel.xy;
    if (tx.x <= 0.0 || tx.y <= 0.0 || u_postTexel.w < 0.5) {
        return rgbM;
    }

    vec3 rgbNW = ResolveTonemap(uv + vec2(-tx.x, -tx.y));
    vec3 rgbNE = ResolveTonemap(uv + vec2( tx.x, -tx.y));
    vec3 rgbSW = ResolveTonemap(uv + vec2(-tx.x,  tx.y));
    vec3 rgbSE = ResolveTonemap(uv + vec2( tx.x,  tx.y));

    float lumaM  = Luma(rgbM);
    float lumaNW = Luma(rgbNW);
    float lumaNE = Luma(rgbNE);
    float lumaSW = Luma(rgbSW);
    float lumaSE = Luma(rgbSE);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    float range = lumaMax - lumaMin;

    vec3 outCol = rgbM;
    // Edge-aware FXAA smoothing where high contrast edge is detected
    if (range >= max(0.045, lumaMax * 0.10)) {
        vec2 dir;
        dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
        dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

        float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125, 0.0078125);
        float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
        dir = clamp(dir * rcpDirMin, vec2_splat(-6.0), vec2_splat(6.0)) * tx;

        vec3 rgbA = 0.5 * (ResolveTonemap(uv + dir * (1.0 / 3.0 - 0.5))
                         + ResolveTonemap(uv + dir * (2.0 / 3.0 - 0.5)));
        vec3 rgbB = rgbA * 0.5 + 0.25 * (ResolveTonemap(uv + dir * -0.5)
                                       + ResolveTonemap(uv + dir *  0.5));
        float lumaB = Luma(rgbB);
        outCol = ((lumaB < lumaMin) || (lumaB > lumaMax)) ? rgbA : rgbB;
    } else if (u_postTexel.z > 0.01) {
        // Subtle Contrast-Adaptive Sharpening in smooth textured interiors
        vec3 avgN = (rgbNW + rgbNE + rgbSW + rgbSE) * 0.25;
        outCol = clamp(outCol + (outCol - avgN) * u_postTexel.z, vec3_splat(0.0), vec3_splat(1.0));
    }
    return outCol;
}

void main()
{
    vec2 uv = v_texcoord0;
    vec2 centered = uv * 2.0 - 1.0;
    float r2 = dot(centered, centered);

    vec3 color;
    float aberration = (u_postEffects.y * 0.0045 + u_postEffects.z * 0.0065) * r2;
    if (aberration > 0.0002) {
        vec2 offset = centered * aberration;
        vec3 bloom = texture2D(s_texBloom, uv).rgb * max(u_postParams.y, 0.0);
        vec3 hdr;
        hdr.r = texture2D(s_texColor, uv + offset).r + bloom.r;
        hdr.g = texture2D(s_texColor, uv).g + bloom.g;
        hdr.b = texture2D(s_texColor, uv - offset).b + bloom.b;
        color = (u_postParams.x > 0.5) ? AcesToneMapPost(hdr) : (hdr / (hdr + vec3_splat(1.0)));
    } else {
        vec3 centerCol = ResolveTonemap(uv);
        color = ApplyFxaaAndCas(uv, centerCol);
    }

    // Screen-space contact darkening before the filmic grade.
    float sceneDepth = texture2D(s_sceneDepth, uv).r;
    float ssao = SampleSsao(uv, sceneDepth);
    color *= mix(1.0, ssao, 0.82);

    // Crisp filmic cool-shadow / warm-highlight grade
    float gradedLum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3_splat(gradedLum), color, 1.08);
    vec3 gradeTint = mix(vec3(0.945, 0.980, 1.055), vec3(1.045, 1.015, 0.955), smoothstep(0.16, 0.86, gradedLum));
    color = clamp(color * gradeTint, vec3_splat(0.0), vec3_splat(1.0));

    if (u_postEffects.w > 0.01) {
        float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
        color = mix(color, vec3_splat(lum) * vec3(1.04, 0.88, 0.88), clamp(u_postEffects.w * 0.65 * smoothstep(0.25, 1.1, r2), 0.0, 0.75));
    }

    float vig = 1.0 - smoothstep(0.45, 1.48, r2) * u_postEffects.x;
    color *= vig;

    if (u_postEffects.y > 0.01) {
        float rim = smoothstep(0.28, 1.15, r2);
        color = mix(color, vec3(0.88, 0.08, 0.06), clamp(rim * u_postEffects.y * 0.58, 0.0, 0.72));
    }

    if (u_postEffects.z > 0.01) {
        color = mix(color, vec3(0.98, 0.99, 1.0), clamp(u_postEffects.z, 0.0, 0.94));
    }

    color = pow(max(color, vec3_splat(0.0)), vec3_splat(1.0 / 2.2));
    gl_FragColor = vec4(color, 1.0);
}
