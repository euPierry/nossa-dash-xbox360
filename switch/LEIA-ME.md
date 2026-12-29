# Nossa Dash no Switch

Os mesmos arquivos de `../nossa-dash` compilados para o Switch. O que era do Xbox está refeito aqui, com os mesmos nomes de função.

São dois programas com o mesmo código: `nossa-dash.nro` abre como homebrew, e `menu.nsp` entra no lugar do menu HOME
(`atmosphere/contents/0100000000001000/exefs.nsp`). Quem faz a troca é a própria dash, em Configurações > Inicialização > Abrir ao ligar.

Num Switch V1 (sistema 23.5.0, Atmosphère 1.12.3) a dash já abriu como homebrew, listou os jogos e recebeu arquivos por FTP. No lugar do menu
HOME ela **ainda não foi conferida**. O que aconteceu fica em `nossa-dash/registro.txt`, no cartão.

| Arquivo | O que faz |
| --- | --- |
| `inc/` | O pedaço do xsdk que a dash usa e os caminhos (`game:` = `sdmc:/nossa-dash`, `hdd:` = o cartão, `nx:` = os jogos instalados) |
| `tela_switch.c`, `shaders/` | O desenho na placa de vídeo, com o deko3d |
| `sistema_switch.c` | Controle, jogos, abrir, desligar, registro e threads |
| `casa_switch.c`, `casa_inicio.c`, `menu.json` | O menu HOME: jogos, perfis, saves, botão HOME, dormir e a volta ao menu original |
| `rede.c` | Esperas do FTP que não prendem o serviço de rede do console |
| `comum.c` | Caminhos e os textos que falavam do Xbox |
| `ausente.c` | O que ainda falta: programas da Loja e chat |
| `testes/` | Desenha as telas e usa o FTP no PC, com jogos inventados |

## Compilar

Com o devkitPro (`switch-dev`, `deko3d`, `uam` e `switch-mbedtls`): `make`. Sem ele, o GitHub compila a cada envio.

## Ver as telas no PC

`python3 testes/rodar.py telas` (precisa de gcc e Pillow).

## FTP

É o `../nossa-dash/ftp.c`, na porta 2121. Aqui ele mostra o cartão inteiro, aceita nomes compridos e renomeia. Na primeira vez a dash cria
`nossa-dash/ftp.cfg` com uma senha sorteada, que aparece em Configurações > Rede e FTP. Sem criptografia: é para a rede de casa.
Para testar no PC: `python3 testes/ftp.py`.

## Testar no console

Siga o [LEIA-ME.txt](LEIA-ME.txt), que vai junto no pacote.

O menu original volta de quatro jeitos: pela dash, segurando L ao ligar, sozinho depois de três partidas em que a tela não ficou cinco
segundos de pé, ou apagando o `exefs.nsp` pelo PC.

## Atualização pela internet

O que entra em `main` é publicado no lançamento `switch` (marcado como teste, para não aparecer como o "latest" do Xbox). Cada programa lê a sua
folha (`atualizar-nro.txt`, `atualizar-menu.txt`), confere o SHA-256 e troca a si mesmo.

## O que falta

- Abrir um `.nro` direto pelo menu: hoje ele abre o menu de homebrew.
- Configurar o Wi-Fi sem passar pelo menu original.
- Chat e os programas da Loja.
- Esconder os atalhos sem sentido aqui, como "Copiar disco" e "Pendrive".
