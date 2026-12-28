# Nossa Dash — um launcher próprio para Xbox 360

Launcher (dashboard) para Xbox 360 desbloqueado, escrito em C com o SDK aberto xsdk (xenosworks), **sem XDK da
Microsoft**. Tem nove estilos completos, e a troca acontece na hora.

Funciona com desbloqueio por **exploit** (Bad Update, ABadAvatar), **RGH** ou **JTAG**.

**[⬇️ Baixar a 0.3](https://github.com/euPierry/nossa-dash-xbox360/releases/latest)** ·
**[📖 Como instalar, passo a passo](docs/TUTORIAL.md)** ·
**[✨ Novidades da 0.3](#novidades-da-03)**

Tem também uma versão para **Nintendo DS**, em testes: [nossa-dash-ds](nossa-dash-ds/README.md).

## Estilos

| Tahoe | SteamOS |
|---|---|
| ![Tahoe](docs/telas/tahoe.jpg) | ![SteamOS](docs/telas/steamos.jpg) |
| **PS5** | **Xbox Series** |
| ![PS5](docs/telas/ps5.jpg) | ![Xbox Series](docs/telas/xbox-series.jpg) |
| **Switch 2** | **Catálogo** |
| ![Switch 2](docs/telas/switch-2.jpg) | ![Catálogo](docs/telas/catalogo.jpg) |
| **Catálogo, mais abertos e coleções** | **Configurações** |
| ![Mais abertos e coleções](docs/telas/catalogo-colecoes.jpg) | ![Configurações](docs/telas/configuracoes.jpg) |
| **Xbox 360** | **Xbox 360, aba de jogos** |
| ![Xbox 360](docs/telas/xbox-360.jpg) | ![Aba de jogos](docs/telas/xbox-360-jogos.jpg) |
| **Painéis** | **Painéis, biblioteca** |
| ![Painéis](docs/telas/paineis.jpg) | ![Biblioteca](docs/telas/paineis-biblioteca.jpg) |
| **Estante** | **Estante inteira** |
| ![Estante](docs/telas/estante.jpg) | ![Estante inteira](docs/telas/estante-inteira.jpg) |

## Novidades da 0.3

> 🚧 **Jogar online pela dash ainda não está pronto.** A função já está em testes, para ser viabilizada numa versão futura.
> Por enquanto, a Comunidade serve para conversar e combinar a partida.

| Loja | Fila de downloads |
|---|---|
| ![Loja](docs/telas/loja.jpg) | ![Fila de downloads](docs/telas/loja-fila.jpg) |

- **Quatro estilos novos:** Catálogo, Xbox 360, Painéis e Estante. Agora são nove.
- **Loja:** 95 ports, emuladores e programas, mais os temas, com busca e categorias.
- **Fila de downloads:** escolha vários itens e eles baixam um atrás do outro, mesmo se você sair da Loja.
- **Comunidade:** no menu, com uma lista de servidores e grupos, salas, chat, party com senha e amigos. O chat é público e vem
  desligado.
- **Aviso de versão nova:** a dash avisa na tela quando sai uma atualização. Um botão baixa, instala e abre de novo.

O texto completo está em [docs/NOTAS-0.3.md](docs/NOTAS-0.3.md).

## O que tem

- Nove estilos: Tahoe, SteamOS, PS5, Xbox Series, Switch 2, Catálogo, Xbox 360, Painéis e Estante, cada um com início e biblioteca próprios
- A Loja, a Comunidade e os atalhos na tela inicial de todos os estilos, e uma página de detalhes para cada jogo (Y)
- LB e RB trocam de área (Início, Biblioteca, Programas). Dentro da biblioteca, Todos, Recentes, Favoritos, Mais abertos, HD e
  Pendrive são escolhidos com o direcional
- Os programas ficam numa área só deles, sem se misturar com os jogos
- No estilo Catálogo, os 10 jogos que você mais abre e coleções
- No estilo Xbox 360, as abas e os blocos da última dash oficial, redesenhados; LB e RB trocam de aba
- No estilo Painéis, a arte de cada jogo em painéis que abrem; para cima e para baixo trocam entre recentes, favoritos e mais abertos
- No estilo Estante, os jogos são caixas numa prateleira e a parede toma a cor da capa escolhida
- Passo a passo na primeira vez: estilo, capas, abrir ao ligar e tamanho da imagem
- Capas, fundos e prints dos jogos baixados do servidor de imagens do Xbox (dá para desligar)
- Prints do jogo selecionado na tela inicial, nos estilos SteamOS e Xbox Series
- Favoritos, recentes, itens ocultos e escolha das pastas de jogos
- Trocar o nome, a capa, o fundo e a categoria (Jogos ou Programas) de qualquer item, e voltar ao original quando quiser
- Até três pendrives ao mesmo tempo, além do HD, da memória interna e dos cartões de memória
- Perfis: escolher com qual entrar ao ligar e quais aparecem na lista (vem desligado)
- Atualização pela internet, direto daqui do GitHub: quando sai uma versão nova, a dash avisa na tela e um botão baixa,
  instala e abre de novo. Também fica em Configurações > Sobre
- Copiar jogo do disco para o HD e ver as pastas do HD e do pendrive
- FTP embutido na porta 2121, **desligado por padrão** (ver Segurança)
- Plugins que carregam junto com a dash, com um filtro de imagem para o Forza Horizon
- Controles Bluetooth, se você tiver o plugin AnyLink 360 (até a 5.3) e um adaptador USB
- Comunidade: servidores e grupos de uma lista aqui do GitHub, salas, chat, parties fechadas,
  mensagens privadas, amigos online e bloqueio. O chat usa uma rede IRC pública (Libera.Chat), vem desligado e só liga
  quando você entra nele. Detalhes em [docs/COMUNIDADE.md](docs/COMUNIDADE.md)
- Loja, com ports, emuladores e temas numa tela só. Os ports e emuladores são de código aberto e vêm da
  página oficial de cada projeto; a dash confere o arquivo antes de instalar e, quando o port usa o seu jogo, mostra o
  que copiar e para onde. Dá para pôr vários na fila de downloads. Os temas são os nove estilos da dash e os da comunidade, e dá para experimentar antes. As
  listas ficam em [loja/ports.txt](loja/ports.txt) e [temas/](temas/LEIA-ME.md)

## Instalar

### 👉 [Tutorial passo a passo, com desenhos](docs/TUTORIAL.md)

Nunca instalou nada no Xbox? Comece por ele: vai do download até a dash aberta e ensina o que fazer se der problema.

**Seu desbloqueio é por exploit**, sem abrir o console? Funciona. A dash foi feita e testada em um
Xbox 360 desbloqueado por software. Só é preciso rodar o exploit de novo quando o Xbox desliga:
[veja o que muda](docs/TUTORIAL.md#meu-desbloqueio-é-por-exploit).

**Resumo para quem já conhece.** Com o Xbox 360 já desbloqueado:

1. Baixe o **NossaDash.zip** em [Releases](https://github.com/euPierry/nossa-dash-xbox360/releases/latest).
2. Copie a pasta `NossaDash` para a raiz do HD do Xbox.
3. Abra `Hdd1:\NossaDash\dash.xex` pelo gerenciador que você já usa.

Os detalhes de FTP e plugins estão em [docs/INSTALAR.txt](docs/INSTALAR.txt).

![Primeira vez](docs/telas/primeira-vez.jpg)

A versão 0.3 foi testada em um console só. Nele a dash, os estilos, a Loja e a atualização pela internet abriram. Ainda não
testamos o chat com duas pessoas, dois pendrives juntos, a pergunta de perfil ao ligar nem cada programa da Loja. O roteiro
está em [docs/TESTE-0.3.md](docs/TESTE-0.3.md). Se algo der errado no seu, abra uma issue.

A contagem das versões recomeçou: a v7.1 passou a se chamar 0.1, e depois vieram a 0.2 e a 0.3.

## Novidades da 0.2

| Editar um jogo | Escolher o perfil |
|---|---|
| ![Editar um jogo](docs/telas/editar-jogo.jpg) | ![Perfis](docs/telas/perfis.jpg) |
| **Atualizar pela internet** | |
| ![Atualizar](docs/telas/atualizar.jpg) | |

- **Editar um jogo:** na biblioteca, aperte START em cima dele e escolha Editar. A capa e o fundo podem ser um JPG ou PNG do HD ou do pendrive.
- **Perfis:** em Configurações > Perfis.
- **Atualizar:** em Configurações > Sobre. A dash confere o arquivo antes de trocar e guarda a versão anterior em
  `NossaDash\dash-anterior.xex`. Quem está na 0.1 ou antes precisa instalar a 0.2 à mão uma vez.

## Compilar

Precisa do toolchain do xsdk (GCC 15 ou mais novo para o PowerPC do Xbox 360, por causa do `#embed`) e CMake 3.25 ou
mais novo.

A atualização pela internet usa o [mbedtls-xenon](https://github.com/xenosworks/mbedtls-xenon). Baixe ao lado da pasta
`nossa-dash` (ou aponte outro lugar com `-DMBEDTLS_XENON=<caminho>`):

```bash
git clone --recurse-submodules https://github.com/xenosworks/mbedtls-xenon
cd nossa-dash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<caminho-do-xsdk>/cmake/xsdk.cmake
cmake --build build
```

O resultado é `build/dash.xex`. A fonte e os ícones já vêm prontos em `atlas.h`, `icons.h` e `arte/atlas.bin`; só rode
`gen_atlas.py` se quiser mudar tamanhos ou ícones.

| Arquivo | O que faz |
|---|---|
| `main.c` | Lista de jogos, ajustes e controle |
| `screens.inc` | Início e biblioteca dos estilos |
| `catalog.inc` | Início, biblioteca e detalhes do estilo Catálogo |
| `blocks.inc` | O mesmo do estilo Xbox 360 |
| `panels.inc` | O mesmo do estilo Painéis |
| `shelf.inc` | O mesmo do estilo Estante |
| `settings.inc` | Configurações, menus, arquivos, cópia de disco e primeira vez |
| `ui.c`, `ui.vert`, `ui.frag` | Desenho na placa de vídeo |
| `covers.c` | Capas, fundos e prints |
| `ftp.c`, `transfer.c`, `pipe.c` | FTP e cópia de disco |
| `drives.inc` | HD, pendrives e cartões |
| `edits.inc` | Nome, capa, fundo e categoria trocados pelo usuário |
| `profiles.inc`, `people.inc` | Perfis do console e a tela de escolha |
| `update.c`, `roots.inc` | Atualização pelo GitHub e os certificados que ela aceita |
| `notice.inc` | O aviso de versão nova por cima da tela |
| `work.c` | Para as tarefas em segundo plano antes de abrir um jogo |
| `tls.c` | Conexão segura usada pela atualização e pelo chat |
| `community.c` | Lista da Comunidade (`comunidade.txt`, baixada do GitHub) |
| `chat.c`, `community.inc` | Chat, salas, parties e amigos, e a tela Comunidade |
| `shop.inc`, `ports.c` | A Loja: a tela, e a lista de ports e emuladores |
| `themes.inc`, `styles.inc`, `looks.c` | Os temas da Loja: os estilos da dash e os da comunidade |
| `package.c` | Baixa um zip ou xex para o HD, confere, instala e remove |

Cada release precisa ter, além do zip, a `dash.xex` solta e um `atualizar.txt` com duas linhas: `versao 0.3` e
`arquivo dash.xex <tamanho em bytes> <sha256>`.

Para preparar um lançamento: mude `VERSION` em `main.c`, a primeira linha de `docs/INSTALAR.txt` e escreva
`docs/NOTAS-<versão>.md`. Com isso na `main`, abra Actions > lancamento > Run workflow. Ele compila, monta os três arquivos e
cria um rascunho em Releases. Confira e clique em Publish release: só aí os consoles recebem a versão nova.

Sem esses dois arquivos o aviso de versão nova não aparece para ninguém. Para ensaiar o aviso sem publicar nada, crie
`NossaDash\teste-url.txt` com o endereço de uma pasta do GitHub terminado em `/` (por exemplo, um ramo de teste em `raw.githubusercontent.com`) que tenha uma `dash.xex` e um `atualizar.txt` com um
número maior. A dash só aceita endereços do GitHub e apaga o arquivo depois de instalar.

Fora da pasta `nossa-dash/`: `servidor/serve.py` é um servidor HTTP somente leitura de jogos extraídos, `tools/` tem
utilitários para pacotes `.xzp` de skins e `index.html` é o primeiro protótipo da interface. A dash não usa nenhum deles.

## Plugins

A pasta do zip já traz dois plugins, com o código em [plugins/](plugins):

| Plugin | O que faz | Vem ligado |
|---|---|---|
| `fsr-forza.xex` | Forza Horizon (o primeiro) com imagem mais nítida, bordas mais lisas e sem o limite de 30 quadros por segundo. BACK + LB liga e desliga o filtro. Nos menus chega a 60; nas corridas fica perto de 30, porque o processador não dá conta | Sim |
| `menu-xbox.xex` | Troca as telas do menu do botão Xbox pelas que você colocar em `NossaDash\sys`. As telas não vêm junto, porque as do sistema são da Microsoft | Não |

Quem manda é o arquivo `NossaDash\plugins.txt`: uma linha por plugin, com o caminho completo. Para desligar um, ponha `#`
no começo da linha. Para usar outro, acrescente o caminho dele.

- O `fsr-forza.xex` foi feito para o Forza Horizon com a atualização 4 (TU4). Se o jogo for diferente, ele não mexe em nada.
- Se o console travar enquanto a dash abre com plugins, a próxima abertura vai sem eles.
- Um plugin ruim pode travar o console. Use só os que você conhece.

Para controles e fones Bluetooth existe o [AnyLink 360](https://github.com/Tupapa2712/AnyLink360), de outro autor. Ele não
vem junto porque o projeto não tem licença que permita redistribuir; baixe direto da página dele.

Para compilar os plugins, use os mesmos comandos da dash dentro de `plugins/`, com `-DCMAKE_BUILD_TYPE=RelWithDebInfo`.

## Segurança

- O FTP só liga se existir `NossaDash\ftp.cfg` com `usuario senha`. Sem o arquivo, nada escuta na rede.
- O FTP não tem criptografia: use só em rede local de confiança, com uma senha que não seja usada em outro lugar.
- Quem entra no FTP pode mandar e apagar arquivos, apertar botões da dash e fotografar a tela dela.
- Os comandos de depuração (ler e gravar memória, copiar qualquer arquivo, carregar plugin) **só existem** se compilar
  com `-DNOSSA_DEBUG=ON`. Nunca distribua um build assim.
- As imagens são baixadas por HTTP simples de `download.xbox.com`.
- A atualização usa HTTPS e confere o certificado, o tamanho e o SHA-256 do arquivo. A dash procura
  versão nova sozinha, ao abrir e a cada meia hora, mas só baixa e instala quando você manda.
- A Loja baixa os programas da página oficial de cada projeto, por HTTPS, e confere o tamanho e o SHA-256 antes de
  instalar. Isso garante que o arquivo é o que o autor publicou, não que o programa não tem defeito.
- O chat é público: qualquer um com a Nossa Dash ou um cliente IRC lê o que se escreve nas salas. A conexão é por TLS
  (porta 6697), com o certificado conferido. Nada conecta até você entrar no chat. Amigos e bloqueados ficam em
  `NossaDash\amigos.txt` e `NossaDash\bloqueados.txt`.

## Aviso legal

Projeto independente, sem ligação com Microsoft, Sony, Nintendo, Valve ou Apple. Os estilos são inspirados na aparência
desses sistemas; os nomes são de seus donos. Não inclui jogos, arquivos de sistema nem XDK. As capas e imagens de jogos
que aparecem nas telas são de seus donos e estão ali só para mostrar a interface. Use por sua conta e risco.

## Licença

MIT, veja [LICENSE](LICENSE). O que veio de outros projetos está em [LICENCAS.txt](LICENCAS.txt). Contribuições são
bem-vindas: abra uma issue ou pull request.
