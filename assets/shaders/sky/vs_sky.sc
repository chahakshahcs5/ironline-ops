$input a_position, a_normal, a_texcoord0
$output v_dir

#include <bgfx_shader.sh>

void main()
{
    v_dir = a_position;
    gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0));
}
