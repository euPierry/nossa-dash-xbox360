# Temas da comunidade

Os temas desta pasta aparecem na aba **Comunidade** da loja de temas da Nossa Dash. Um tema muda as cores e, se quiser, o
papel de parede de um dos estilos da dash. Ele só tem texto e imagem, nunca programa.

## Como enviar o seu

1. Crie uma pasta em `temas/` com o nome do tema, só com letras minúsculas sem acento, números e traço. Exemplo: `noite-roxa`.
2. Ponha nela um `tema.txt` em UTF-8:

   ```
   nome Noite roxa
   autor Seu nome
   descricao Uma frase curta sobre o tema.
   base catalogo
   cores FF120A1E FFFFFFFF FFC9B8E0 FF241638 26FFFFFF FFA259FF FF1A1029
   ```

3. Se quiser, ponha também estas imagens, em JPG, com até 600 KB cada:
   - `previa.jpg`, 960x540: a imagem da loja. Sem ela, a loja mostra a arte do estilo de base. Deixe o lado esquerdo
     escuro e calmo, porque o nome do tema fica por cima.
   - `papel.jpg`, 1280x720: o papel de parede. Só aparece nas bases `tahoe` e `xbox-360`.
4. Rode `python3 temas/gerar.py`. Ele diz o que falta e atualiza a `lista.txt`.
5. Abra um pull request com a pasta e a `lista.txt`. O tema entra na loja quando for aprovado.

Use só imagens suas ou que você tem permissão para distribuir, e nada de logotipo de outras empresas.

## Os campos

`base` é o estilo que dá a disposição da tela: `tahoe`, `steamos`, `ps5`, `xbox-series`, `switch-2`, `catalogo`, `xbox-360`,
`paineis` ou `estante`.

`cores` são sete, nesta ordem, no formato AARRGGBB (AA é a opacidade: `FF` é cheia, `00` é invisível):

| Ordem | Cor | Onde aparece |
|---|---|---|
| 1 | Fundo | atrás de tudo |
| 2 | Texto | títulos e nomes |
| 3 | Texto fraco | explicações e horários |
| 4 | Cartão | blocos e quadros |
| 5 | Linha | divisórias e contornos |
| 6 | Destaque | seleção e botões |
| 7 | Painel | menus e janelas |

O texto precisa ficar legível sobre o fundo, o cartão e o painel.

## Limites

Nome e autor têm até 39 letras e a descrição, até 127 (letra com acento conta como duas). A loja mostra até 24 temas.
