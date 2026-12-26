#version 450
// copia de uma tela guardada: a "cor" do vertice leva a posicao na textura
layout(location = 0) in vec4 v_color;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_tela;

void main()
{
	o_color = texture(u_tela, v_color.xy);
}
