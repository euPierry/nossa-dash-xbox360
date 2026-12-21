#version 450
// três cantos de um retângulo que cobre a tela
void main()
{
	float x = gl_VertexIndex == 0 ? -1.0 : 1.0;
	float y = gl_VertexIndex == 2 ? -1.0 : 1.0;
	gl_Position = vec4(x, y, 0.0, 1.0);
}
