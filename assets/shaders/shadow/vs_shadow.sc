$input a_position, a_normal, a_texcoord0
$output v_shadowPos

#include <bgfx_shader.sh>

void main()
{
    vec4 clip = mul(u_modelViewProj, vec4(a_position, 1.0));
    v_shadowPos = clip;
    gl_Position = clip;
}
