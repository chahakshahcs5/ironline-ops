$input v_shadowPos

#include <bgfx_shader.sh>

uniform vec4 u_shadowParams; // x = homogeneousDepth (0 or 1), y = texelSize, z = originBottomLeft, w = enabled

void main()
{
    float depth = v_shadowPos.z / max(v_shadowPos.w, 0.0001);
    if (u_shadowParams.x > 0.5) {
        depth = depth * 0.5 + 0.5;
    }
    gl_FragColor = vec4(depth, depth, depth, 1.0);
}
