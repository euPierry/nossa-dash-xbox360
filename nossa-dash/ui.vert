#version 450
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 a_local;
layout(location = 4) in vec4 a_shape;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec4 v_local;
layout(location = 3) out vec4 v_shape;

void main()
{
	// pixels de 1280x720 para o espaço de recorte, y para cima; no Xenos o centro do pixel fica na coordenada inteira
	gl_Position = vec4((a_position.x - 0.5) / 640.0 - 1.0, 1.0 - (a_position.y - 0.5) / 360.0, 0.0, 1.0);
	v_uv = a_uv;
	v_color = a_color;
	v_local = a_local;
	v_shape = a_shape;
}
