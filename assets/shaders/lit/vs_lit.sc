$input a_position, a_normal, a_texcoord0
$output v_worldPos, v_normal, v_texcoord0, v_shadowCoord, v_shadowCoordFar, v_localPos

#include <bgfx_shader.sh>

uniform mat4 u_lightMtx;
uniform mat4 u_lightMtxFar;

void main()
{
    vec4 worldPos = mul(u_model[0], vec4(a_position, 1.0));
    vec3 worldNrm = normalize(mul(u_model[0], vec4(a_normal, 0.0)).xyz);
    v_worldPos = worldPos.xyz;
    v_normal = worldNrm;
    v_texcoord0 = a_texcoord0;
    v_localPos = a_position;
    // Normal-offset shadow sample mitigates acne stripes on sloped armor & concrete ramps
    v_shadowCoord = mul(u_lightMtx, worldPos + vec4(worldNrm * 0.042, 0.0));
    v_shadowCoordFar = mul(u_lightMtxFar, worldPos + vec4(worldNrm * 0.060, 0.0));
    gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
}
