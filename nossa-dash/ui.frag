#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec4 v_local; // posição a partir do centro e metade do tamanho
layout(location = 3) in vec4 v_shape; // raio, 1/suavidade, espessura do anel
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_texture;

void main()
{
	// distância até a borda do retângulo de cantos redondos: negativa por dentro
	vec2 q = abs(v_local.xy) - v_local.zw + v_shape.xx;
	// sem length(): o compilador soma também os outros dois componentes do registro (a espessura entrava na conta)
	float qx = max(q.x, 0.0);
	float qy = max(q.y, 0.0);
	float d = sqrt(qx * qx + qy * qy) + min(max(q.x, q.y), 0.0) - v_shape.x;
	float outer = clamp(0.5 - d * v_shape.y, 0.0, 1.0);
	float inner = clamp(0.5 + (d + v_shape.z) * v_shape.y, 0.0, 1.0);
	float a = outer * inner;
	a = a * a * (3.0 - 2.0 * a);
	vec4 c = v_color * texture(u_texture, v_uv);
	o_color = vec4(c.rgb, c.a * a);
}
