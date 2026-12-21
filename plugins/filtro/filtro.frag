#version 450
// Nitidez suave (RCAS do FSR 1, AMD, MIT) + suavização de bordas simples + contraste e saturação.
layout(set = 0, binding = 0) uniform sampler2D img;
layout(location = 0) out vec4 cor;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main()
{
	const vec2 px = vec2(1.0 / 1280.0, 1.0 / 720.0);
	vec2 uv = gl_FragCoord.xy * px;
	vec3 e = texture(img, uv).rgb;
	vec3 b = texture(img, uv + vec2(0.0, -px.y)).rgb;
	vec3 d = texture(img, uv + vec2(-px.x, 0.0)).rgb;
	vec3 f = texture(img, uv + vec2(px.x, 0.0)).rgb;
	vec3 h = texture(img, uv + vec2(0.0, px.y)).rgb;
	vec3 mn = min(min(b, d), min(f, h));
	vec3 mx = max(max(b, d), max(f, h));
	// nitidez com metade da força de antes
	vec3 hitMin = mn / (4.0 * mx + 0.0001);
	vec3 hitMax = (vec3(1.0) - mx) / (4.0 * mn - 4.0001);
	vec3 l = max(-hitMin, hitMax);
	float lobe = max(-0.09, min(max(l.r, max(l.g, l.b)), 0.0));
	vec3 s = (lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0);
	// bordas: mistura com os vizinhos ao longo da borda, onde o contraste é alto
	float le = luma(e), lb = luma(b), ld = luma(d), lf = luma(f), lh = luma(h);
	float faixa = max(max(max(lb, ld), max(lf, lh)), le) - min(min(min(lb, ld), min(lf, lh)), le);
	float vert = abs(lb + lh - 2.0 * le), horiz = abs(ld + lf - 2.0 * le);
	vec3 ao_longo = vert > horiz ? (d + f) * 0.5 : (b + h) * 0.5;
	float borda = clamp((faixa - 0.06) * 4.0, 0.0, 0.5);
	vec3 saida = mix(s, mix(e, ao_longo, 0.6), borda * 2.0);
	// cor: um pouco mais de contraste e saturação
	saida = (saida - 0.5) * 1.08 + 0.5;
	float y = luma(saida);
	saida = mix(vec3(y), saida, 1.15);
	cor = vec4(clamp(saida, 0.0, 1.0), 1.0);
}
