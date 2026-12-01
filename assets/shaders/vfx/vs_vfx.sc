$input a_position, a_texcoord0, a_color0
$output v_color0, v_texcoord0, v_worldPos

#include <bgfx_shader.sh>

void main()
{
    v_color0 = a_color0;
    v_texcoord0 = a_texcoord0;
    v_worldPos = a_position;
    gl_Position = mul(u_viewProj, vec4(a_position, 1.0));
}
