$input v_color0, v_texcoord0, v_worldPos

#include <bgfx_shader.sh>

SAMPLER2D(s_vfxAtlas, 0);

uniform vec4 u_lightDir;     // xyz = sun direction
uniform vec4 u_lightColor;   // rgb = sun tint, w = sunIntensity
uniform vec4 u_ambientColor; // rgb = ambient
uniform vec4 u_cameraPos;    // xyz = camera world pos
uniform vec4 u_fogColor;     // rgb = fog color, w = fogDensity
uniform vec4 u_postParams;   // z = thermalMode
uniform vec4 u_vfxParams;    // x = additiveMode (0=alpha smoke/dust, 1=additive flash/tracer/sparks)

void main()
{
    vec2 uv = v_texcoord0.xy;
    if (u_vfxParams.y > 0.5) {
        // Four authored sub-frames per atlas cell, selected by time and a
        // stable per-particle phase so clouds and flashes actually animate.
        const vec2 grid = vec2(4.0, 2.0);
        vec2 atlasUv = uv * grid;
        vec2 cell = floor(atlasUv);
        vec2 local = fract(atlasUv);
        float seed = fract(sin(dot(v_worldPos.xz + vec2(v_worldPos.y, v_worldPos.y * 0.7), vec2(12.9898, 78.233))) * 43758.5453);
        float frame = floor(fract(u_postParams.w * 2.2 + seed) * 4.0);
        vec2 frameOffset = vec2(mod(frame, 2.0), floor(frame * 0.5)) * 0.5;
        uv = (cell + frameOffset + local * 0.5) / grid;
    }
    vec4 tex = texture2D(s_vfxAtlas, uv);
    vec3 tint = pow(max(v_color0.rgb, vec3_splat(0.0)), vec3_splat(2.2));
    float hdrScale = max(v_texcoord0.z, 1.0);

    vec3 rgb = tex.rgb * tint;
    float alpha = tex.a * v_color0.a;

    if (u_vfxParams.x > 0.5) {
        // Hot incandescent core boost for muzzle flashes, tracers, sparks, and thermal fire
        float hotness = clamp(dot(tex.rgb, vec3(0.3, 0.59, 0.11)), 0.0, 1.0);
        rgb = mix(rgb, vec3(1.0, 0.96, 0.84) * tint, hotness * 0.35);
        rgb *= alpha * hdrScale;
    } else {
        // Directional sun-lit volumetric smoke & dust cloud illumination
        vec3 sunWarm = u_lightColor.rgb * min(u_lightColor.w * 0.35, 1.15);
        vec3 smokeLit = mix(u_ambientColor.rgb * 0.95, u_ambientColor.rgb + sunWarm * 0.55, clamp(tex.g * 0.75 + 0.25, 0.0, 1.0));
        rgb *= max(smokeLit, vec3_splat(0.28)) * hdrScale;
    }

    if (alpha < 0.008) {
        discard;
    }

    float camDist = length(u_cameraPos.xyz - v_worldPos);
    if (u_postParams.z > 0.5 && u_vfxParams.x < 0.5) {
        rgb *= 0.45;
    } else if (u_fogColor.w > 0.0) {
        float fogAmt = clamp(1.0 - exp(-camDist * u_fogColor.w * 0.80), 0.0, 0.85);
        if (u_vfxParams.x > 0.5) {
            rgb *= (1.0 - fogAmt * 0.65);
        } else {
            rgb = mix(rgb, u_fogColor.rgb, fogAmt);
        }
    }

    gl_FragColor = vec4(rgb, alpha);
}
