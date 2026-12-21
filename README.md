# Nossa Dash — um launcher próprio para Xbox 360

Launcher (dashboard) para Xbox 360 com visual inspirado no SteamOS, escrito em C com o SDK aberto
xsdk (xenosworks) — **sem XDK da Microsoft**.

![Launcher](docs/launcher.jpg)

## O que tem

- Biblioteca de jogos em fileira de capas, com capa em destaque, favoritos e atualização de capas
- Interface desenhada com shaders próprios (`ui.c`, `ui.vert`, `ui.frag`) e fonte Inter em atlas (`gen_atlas.py`)
- Menu lateral: biblioteca, consoles, rede, energia, configurações
- Copiador de disco com leitura e gravação em paralelo (`pipe.c`)
- Servidor FTP de manutenção embutido, porta 2121, **desligado por padrão** (ver Segurança)
- `servidor/serve.py`: servidor HTTP somente leitura de jogos extraídos, para a dash copiar pela rede local
- `tools/`: utilitários para pacotes `.xzp` de skins (`xzp.py`) e protótipos

## Instalar (pronto para usar)

Baixe o **NossaDash.zip** em [Releases](https://github.com/servidor123456/nossa-dash-xbox360/releases/latest), copie a pasta `NossaDash` para a raiz do HD do Xbox e abra `dash.xex` pelo seu gerenciador; na primeira abertura um setup deixa você escolher estilo, capas e se ela abre ao ligar o console. Passo a passo em [docs/INSTALAR.txt](docs/INSTALAR.txt). Requer Xbox 360 desbloqueado (RGH/JTAG).

## Compilar

Precisa do toolchain do xsdk (gcc para PowerPC do Xbox 360 + CMake ≥ 3.25).

```bash
cd nossa-dash
cmake -B build -DCMAKE_TOOLCHAIN_FILE=<caminho-do-xsdk>/cmake/xsdk.cmake -G Ninja
cmake --build build
```

O resultado é `build/dash.xex` (compilado e conferido com o xsdk; **ainda não há relato de teste em outros consoles**).
`atlas.h` (fonte Inter, licença OFL, gerado por `gen_atlas.py`) e `stb_image.h` (domínio público) já vêm no repositório.
Crie `game:\ftp.cfg` só se quiser o FTP.

O resultado é um `dash.xex`. Copie para o console e rode pelo seu método de execução de homebrew.
Os binários **não** são distribuídos aqui; compile você mesmo.

## Segurança

- O FTP só liga se existir `game:\ftp.cfg` com `usuario senha` (senha com 6+ caracteres). Sem o arquivo, nada escuta na rede.
- O FTP não tem criptografia: use só em rede local de confiança e troque a senha.
- Comandos de depuração (ler/gravar memória, copiar qualquer arquivo, carregar plugin) **só existem** se compilar com
  `-DNOSSA_DEBUG=ON`. Nunca distribua um build assim.
- Capas são baixadas por HTTP simples de `download.xbox.com`.

## Aviso legal

Projeto independente, sem afiliação com a Microsoft. Não inclui jogos, arquivos de sistema, XDK nem material
protegido. Capas e nomes de jogos que aparecem na imagem são de seus donos e estão ali só para mostrar a interface.
`tools/mspack` é um trecho do libmspack (LGPL). Use por sua conta e risco.

## Licença

MIT — veja [LICENSE](LICENSE). Contribuições são bem-vindas: abra uma issue ou pull request.
