$input v_texcoord0

#include <bgfx_shader.sh>

SAMPLER2D(s_texColor, 0);

uniform vec4 u_postTexel; // xy = 1/srcSize, z = passMode (0=extract+downsample, 1=blurH, 2=blurV), w = threshold

vec3 PrefilterBloom(vec3 c, float threshold)
{
    float br = max(c.r, max(c.g, c.b));
    float knee = threshold * 0.45 + 0.0001;
    float soft = clamp(br - threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee);
    float contrib = max(soft, br - threshold) / max(br, 0.0001);
    return min(c * contrib, vec3_splat(6.5));
}

void main()
{
    vec2 uv = v_texcoord0;
    vec2 tx = u_postTexel.xy;
    float mode = u_postTexel.z;

    if (mode < 0.5) {
        // 4-tap anti-firefly Karis-weighted bright extract from HDR scene
        vec3 c0 = texture2D(s_texColor, uv + tx * vec2(-0.5, -0.5)).rgb;
        vec3 c1 = texture2D(s_texColor, uv + tx * vec2( 0.5, -0.5)).rgb;
        vec3 c2 = texture2D(s_texColor, uv + tx * vec2(-0.5,  0.5)).rgb;
        vec3 c3 = texture2D(s_texColor, uv + tx * vec2( 0.5,  0.5)).rgb;
        float th = max(u_postTexel.w, 0.75);
        vec3 b = (PrefilterBloom(c0, th) + PrefilterBloom(c1, th)
                + PrefilterBloom(c2, th) + PrefilterBloom(c3, th)) * 0.25;
        gl_FragColor = vec4(b, 1.0);
    } else {
        // Wide 13-tap separable Gaussian: gives emissives and flashes a broad,
        // atmospheric halo instead of a tight 9-tap smudge.
        vec2 stepDir = ((mode < 1.5) ? vec2(tx.x, 0.0) : vec2(0.0, tx.y)) * 1.55;
        vec3 sum = texture2D(s_texColor, uv).rgb * 0.1964826;
        sum += (texture2D(s_texColor, uv + stepDir * 1.4117647).rgb
              + texture2D(s_texColor, uv - stepDir * 1.4117647).rgb) * 0.2969070;
        sum += (texture2D(s_texColor, uv + stepDir * 3.2941176).rgb
              + texture2D(s_texColor, uv - stepDir * 3.2941176).rgb) * 0.0944704;
        sum += (texture2D(s_texColor, uv + stepDir * 5.1764706).rgb
              + texture2D(s_texColor, uv - stepDir * 5.1764706).rgb) * 0.0103814;
        gl_FragColor = vec4(sum, 1.0);
    }
}
