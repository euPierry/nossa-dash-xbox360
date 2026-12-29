# Nossa Dash no Switch

Os mesmos arquivos de `../nossa-dash` compilados para o Switch. O que era do Xbox está refeito aqui, com os mesmos nomes de função.

**Ainda é um teste.** O `nossa-dash.nro` abre pelo menu de homebrew. Tomar o lugar do menu HOME é a próxima parte, e nada aqui rodou num console até agora.

| Arquivo | O que faz |
| --- | --- |
| `inc/` | O pedaço do xsdk que a dash usa e os caminhos (`game:` = `sdmc:/nossa-dash`, `hdd:` = o cartão, `nx:` = os jogos instalados) |
| `tela_switch.c`, `shaders/` | O desenho na placa de vídeo, com o deko3d |
| `sistema_switch.c` | Controle, jogos, abrir, desligar, registro e threads |
| `comum.c` | Caminhos e os textos que falavam do Xbox |
| `ausente.c` | O que ainda falta: FTP, Loja, chat, downloads e atualização |
| `testes/` | Desenha as telas no PC, com jogos inventados |

## Compilar

Com o devkitPro (`switch-dev`, `deko3d` e `uam`): `make`. Sem ele, o GitHub compila a cada envio.

## Ver as telas no PC

`python3 testes/rodar.py telas` (precisa de gcc e Pillow).

## Testar no console

Copie `nossa-dash.nro` para a pasta `switch` do cartão e abra segurando R ao iniciar um jogo, para ter a memória toda. Nada do sistema é
trocado: para tirar, apague o arquivo e a pasta `nossa-dash` do cartão. Se algo der errado, o que aconteceu fica em `nossa-dash/registro.txt`.

## O que falta

- Tomar o lugar do menu HOME, com uma saída segura para o menu original.
- Rede: Loja, chat, downloads e atualização.
- Esconder os atalhos sem sentido aqui, como "Copiar disco" e "Pendrive".
