#version 460
// a mesma conta de nossa-dash/ui.frag
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec4 v_local;
layout(location = 3) in vec4 v_shape;
layout(location = 0) out vec4 o_color;
layout(binding = 0) uniform sampler2D u_texture;

void main()
{
	vec2 q = abs(v_local.xy) - v_local.zw + v_shape.xx;
	float d = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - v_shape.x;
	float outer = clamp(0.5 - d * v_shape.y, 0.0, 1.0);
	float inner = clamp(0.5 + (d + v_shape.z) * v_shape.y, 0.0, 1.0);
	float a = outer * inner;
	a = a * a * (3.0 - 2.0 * a);
	vec4 c = v_color * texture(u_texture, v_uv);
	o_color = vec4(c.rgb, c.a * a);
}
