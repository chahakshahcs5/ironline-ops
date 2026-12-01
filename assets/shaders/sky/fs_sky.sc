$input v_dir

#include <bgfx_shader.sh>

uniform vec4 u_lightDir;     // xyz = normalized dir TO sun
uniform vec4 u_lightColor;   // rgb = sun color, w = intensity
uniform vec4 u_skyZenith;    // rgb = zenith tint, w = cloud density
uniform vec4 u_skyHorizon;   // rgb = horizon tint, w = haze
uniform vec4 u_postParams;   // x = acesEnabled, y = timeSec, z = thermalMode

float Hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float ValueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = Hash21(i);
    float b = Hash21(i + vec2(1.0, 0.0));
    float c = Hash21(i + vec2(0.0, 1.0));
    float d = Hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float CloudFbm(vec2 uv)
{
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += amp * ValueNoise(uv);
        uv = uv * 2.07 + vec2(13.1, 7.7);
        amp *= 0.5;
    }
    return v;
}

void main()
{
    vec3 dir = normalize(v_dir);
    vec3 sun = normalize(u_lightDir.xyz);
    float elev = clamp(dir.y, -0.25, 1.0);
    float upT = pow(clamp(max(elev, 0.0), 0.0, 1.0), 0.52);

    vec3 zenith = u_skyZenith.rgb;
    vec3 horizon = u_skyHorizon.rgb;
    vec3 sky = mix(horizon, zenith, upT);

    // Subtle below-horizon ground reflection blend
    if (elev < 0.0) {
        sky = mix(horizon * 0.65, horizon * 0.30, clamp(-elev * 4.0, 0.0, 1.0));
    }

    // Mie forward scatter + crisp solar disc
    float sunDot = max(dot(dir, sun), 0.0);
    float mieWide = pow(sunDot, 5.0) * (0.28 + 0.32 * u_skyHorizon.w);
    float mieTight = pow(sunDot, 48.0) * 0.65;
    float sunDisc = smoothstep(0.9992, 0.99975, sunDot);
    vec3 sunTint = u_lightColor.rgb * min(u_lightColor.w * 0.38, 1.4);
    sky += sunTint * (mieWide + mieTight) + u_lightColor.rgb * (sunDisc * 12.0);

    // Drifting multi-octave volumetric high clouds lit on sunward edge
    float cloudDensity = clamp(u_skyZenith.w, 0.0, 1.0);
    if (dir.y > 0.025 && cloudDensity > 0.01) {
        vec2 cUv = dir.xz / (dir.y + 0.16);
        vec2 drift = vec2(u_postParams.y * 0.014, u_postParams.y * 0.008);
        float c1 = CloudFbm(cUv * 1.15 + drift);
        float c2 = CloudFbm(cUv * 2.35 - drift * 0.6);
        float mask = smoothstep(0.52 - 0.18 * cloudDensity, 0.86, c1 * 0.72 + c2 * 0.35);
        float horizonFade = smoothstep(0.025, 0.22, dir.y);
        float silverLining = pow(sunDot, 3.0) * 0.55 + 0.45;
        vec3 cloudLit = mix(horizon * 0.92, vec3(1.0, 0.97, 0.92) * max(u_lightColor.w * 0.42, 0.85), silverLining);
        vec3 cloudShadow = mix(horizon * 0.55, zenith * 0.72, 0.35);
        vec3 cloudCol = mix(cloudShadow, cloudLit, smoothstep(0.25, 0.85, c2));
        sky = mix(sky, cloudCol, mask * horizonFade * (0.55 + 0.35 * cloudDensity));
    }

    if (u_postParams.z > 0.5) {
        sky = vec3(0.02, 0.04, 0.12);
    }

    gl_FragColor = vec4(max(sky, vec3_splat(0.0)), 1.0);
}
