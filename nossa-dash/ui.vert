#version 450
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec4 a_color;
layout(location = 2) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;

void main()
{
	// pixels de 1280x720 para o espaço de recorte, y para cima
	gl_Position = vec4(a_position.x / 640.0 - 1.0, 1.0 - a_position.y / 360.0, 0.0, 1.0);
	v_uv = a_uv;
	v_color = a_color;
}
