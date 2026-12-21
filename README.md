# Nossa Dash — um launcher próprio para Xbox 360

Launcher (dashboard) para Xbox 360 desbloqueado, escrito em C com o SDK aberto xsdk (xenosworks), **sem XDK da
Microsoft**. Vem com cinco estilos completos, e a troca acontece na hora.

| Tahoe | SteamOS |
|---|---|
| ![Tahoe](docs/telas/tahoe.jpg) | ![SteamOS](docs/telas/steamos.jpg) |
| **PS5** | **Xbox Series** |
| ![PS5](docs/telas/ps5.jpg) | ![Xbox Series](docs/telas/xbox-series.jpg) |
| **Switch 2** | **Configurações** |
| ![Switch 2](docs/telas/switch-2.jpg) | ![Configurações](docs/telas/configuracoes.jpg) |

## O que tem

- Cinco estilos: Tahoe, SteamOS, PS5, Xbox Series e Switch 2, cada um com início, biblioteca e configurações próprios
- Passo a passo na primeira vez: estilo, capas, abrir ao ligar e tamanho da imagem
- Capas, fundos e prints dos jogos baixados do servidor de imagens do Xbox (dá para desligar)
- Prints do jogo selecionado na tela inicial, nos estilos SteamOS e Xbox Series
- Favoritos, recentes, itens ocultos e escolha das pastas de jogos
- Copiar jogo do disco para o HD e ver as pastas do HD e do pendrive
- FTP embutido na porta 2121, **desligado por padrão** (ver Segurança)
- Controles Bluetooth, se você tiver o plugin AnyLink 360 e um adaptador USB

## Instalar

Precisa de um Xbox 360 desbloqueado (RGH/JTAG).

1. Baixe o **NossaDash.zip** em [Releases](https://github.com/servidor123456/nossa-dash-xbox360/releases/latest).
2. Copie a pasta `NossaDash` para a raiz do HD do Xbox.
3. Abra `Hdd1:\NossaDash\dash.xex` pelo gerenciador que você já usa.

O passo a passo completo está em [docs/INSTALAR.txt](docs/INSTALAR.txt).

![Primeira vez](docs/telas/primeira-vez.jpg)

A versão 7.0 foi testada em um console só. Se algo der errado no seu, abra uma issue.

## Compilar

Precisa do toolchain do xsdk (GCC 15 ou mais novo para o PowerPC do Xbox 360, por causa do `#embed`) e CMake 3.25 ou
mais novo.

```bash
cd nossa-dash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<caminho-do-xsdk>/cmake/xsdk.cmake
cmake --build build
```

O resultado é `build/dash.xex`. A fonte e os ícones já vêm prontos em `atlas.h`, `icons.h` e `arte/atlas.bin`; só rode
`gen_atlas.py` se quiser mudar tamanhos ou ícones.

| Arquivo | O que faz |
|---|---|
| `main.c` | Lista de jogos, ajustes e controle |
| `screens.inc` | Início e biblioteca dos cinco estilos |
| `settings.inc` | Configurações, menus, arquivos, cópia de disco e primeira vez |
| `ui.c`, `ui.vert`, `ui.frag` | Desenho na placa de vídeo |
| `covers.c` | Capas, fundos e prints |
| `ftp.c`, `transfer.c`, `pipe.c` | FTP e cópia de disco |

Fora da pasta `nossa-dash/`: `servidor/serve.py` é um servidor HTTP somente leitura de jogos extraídos, `tools/` tem
utilitários para pacotes `.xzp` de skins e `index.html` é o primeiro protótipo da interface. A dash não usa nenhum deles.

## Plugins

Se existir `NossaDash\plugins.txt`, a dash carrega os plugins listados nele ao abrir, um caminho por linha:

```
\Device\Harddisk0\Partition1\NossaDash\meu-plugin.xex
```

Um plugin ruim pode travar o console. Use só os que você conhece.

## Segurança

- O FTP só liga se existir `NossaDash\ftp.cfg` com `usuario senha`. Sem o arquivo, nada escuta na rede.
- O FTP não tem criptografia: use só em rede local de confiança, com uma senha que não seja usada em outro lugar.
- Quem entra no FTP pode mandar e apagar arquivos, apertar botões da dash e fotografar a tela dela.
- Os comandos de depuração (ler e gravar memória, copiar qualquer arquivo, carregar plugin) **só existem** se compilar
  com `-DNOSSA_DEBUG=ON`. Nunca distribua um build assim.
- As imagens são baixadas por HTTP simples de `download.xbox.com`.

## Aviso legal

Projeto independente, sem ligação com Microsoft, Sony, Nintendo, Valve ou Apple. Os estilos são inspirados na aparência
desses sistemas; os nomes são de seus donos. Não inclui jogos, arquivos de sistema nem XDK. As capas e imagens de jogos
que aparecem nas telas são de seus donos e estão ali só para mostrar a interface. Use por sua conta e risco.

## Licença

MIT, veja [LICENSE](LICENSE). O que veio de outros projetos está em [LICENCAS.txt](LICENCAS.txt). Contribuições são
bem-vindas: abra uma issue ou pull request.
