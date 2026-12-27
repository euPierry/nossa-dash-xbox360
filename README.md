# Nossa Dash — um launcher próprio para Xbox 360

Launcher (dashboard) para Xbox 360 desbloqueado, escrito em C com o SDK aberto xsdk (xenosworks), **sem XDK da
Microsoft**. Vem com cinco estilos completos, e a troca acontece na hora.

Funciona com desbloqueio por **exploit** (Bad Update, ABadAvatar), **RGH** ou **JTAG**.

**[⬇️ Baixar a 0.2](https://github.com/euPierry/nossa-dash-xbox360/releases/latest)** ·
**[📖 Como instalar, passo a passo](docs/TUTORIAL.md)** ·
**[🚧 O que vem na 0.3](#chegando-na-03)**

## Estilos da 0.2

| Tahoe | SteamOS |
|---|---|
| ![Tahoe](docs/telas/tahoe.jpg) | ![SteamOS](docs/telas/steamos.jpg) |
| **PS5** | **Xbox Series** |
| ![PS5](docs/telas/ps5.jpg) | ![Xbox Series](docs/telas/xbox-series.jpg) |
| **Switch 2** | **Configurações** |
| ![Switch 2](docs/telas/switch-2.jpg) | ![Configurações](docs/telas/configuracoes.jpg) |

## Chegando na 0.3

> 🚧 **Ainda não dá para baixar.** A 0.3 está em teste e pode mudar até sair. O que está no download de hoje é a 0.2.

| Catálogo | Xbox 360 |
|---|---|
| ![Catálogo](docs/telas/catalogo.jpg) | ![Xbox 360](docs/telas/xbox-360.jpg) |
| **Painéis** | **Estante** |
| ![Painéis](docs/telas/paineis.jpg) | ![Estante](docs/telas/estante.jpg) |

- **Quatro estilos novos**, que se juntam aos cinco de hoje:
  - **Catálogo:** a arte do jogo no topo, os 10 jogos que você mais abre, coleções e uma página para cada jogo.
  - **Xbox 360:** as abas e os blocos da última dash oficial, redesenhados.
  - **Painéis:** cada jogo é uma faixa com a arte dele, que abre quando você passa por ela.
  - **Estante:** os jogos ficam em pé numa prateleira, e a parede toma a cor da capa.
- **Aviso de versão nova:** a dash avisa na tela quando sai uma atualização. Um botão baixa, instala e abre de novo.
- **Comunidade:** uma área no menu com lista de servidores para jogar online, salas, chat, party com senha, mensagens
  privadas e amigos. O chat é público, vem desligado e serve para combinar a partida: ele ainda não liga um console ao
  outro para jogar. Falta testar com mais de uma pessoa.

Em desenvolvimento, ainda sem versão certa: **chat de voz** nas salas da Comunidade.

## O que tem na 0.2

- Cinco estilos: Tahoe, SteamOS, PS5, Xbox Series e Switch 2, cada um com início, biblioteca e configurações próprios
- Passo a passo na primeira vez: estilo, capas, abrir ao ligar e tamanho da imagem
- Capas, fundos e prints dos jogos baixados do servidor de imagens do Xbox (dá para desligar)
- Prints do jogo selecionado na tela inicial, nos estilos SteamOS e Xbox Series
- Favoritos, recentes, itens ocultos e escolha das pastas de jogos
- Trocar o nome, a capa, o fundo e a categoria (Jogos ou Programas) de qualquer item, e voltar ao original quando quiser
- Até três pendrives ao mesmo tempo, além do HD, da memória interna e dos cartões de memória
- Perfis: escolher com qual entrar ao ligar e quais aparecem na lista (vem desligado)
- Atualização pela internet, direto daqui do GitHub, em Configurações > Sobre
- Copiar jogo do disco para o HD e ver as pastas do HD e do pendrive
- FTP embutido na porta 2121, **desligado por padrão** (ver Segurança)
- Plugins que carregam junto com a dash, com um filtro de imagem para o Forza Horizon
- Controles Bluetooth, se você tiver o plugin AnyLink 360 e um adaptador USB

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

A versão 0.2 foi testada em um console só. Nele ainda não deu para testar dois pendrives juntos nem a pergunta de perfil ao
ligar. Se algo der errado no seu, abra uma issue.

A contagem das versões recomeçou: a v7.1 passou a se chamar 0.1, e a seguinte é a 0.2.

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
| `screens.inc` | Início e biblioteca dos cinco estilos |
| `settings.inc` | Configurações, menus, arquivos, cópia de disco e primeira vez |
| `ui.c`, `ui.vert`, `ui.frag` | Desenho na placa de vídeo |
| `covers.c` | Capas, fundos e prints |
| `ftp.c`, `transfer.c`, `pipe.c` | FTP e cópia de disco |
| `drives.inc` | HD, pendrives e cartões |
| `edits.inc` | Nome, capa, fundo e categoria trocados pelo usuário |
| `profiles.inc`, `people.inc` | Perfis do console e a tela de escolha |
| `update.c`, `roots.inc` | Atualização pelo GitHub e os certificados que ela aceita |
| `work.c` | Para as tarefas em segundo plano antes de abrir um jogo |

Cada release precisa ter, além do zip, a `dash.xex` solta e um `atualizar.txt` com duas linhas: `versao 0.2` e
`arquivo dash.xex <tamanho em bytes> <sha256>`.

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
- A atualização usa HTTPS e confere o certificado, o tamanho e o SHA-256 do arquivo. Só acontece quando você manda.

## Aviso legal

Projeto independente, sem ligação com Microsoft, Sony, Nintendo, Valve ou Apple. Os estilos são inspirados na aparência
desses sistemas; os nomes são de seus donos. Não inclui jogos, arquivos de sistema nem XDK. As capas e imagens de jogos
que aparecem nas telas são de seus donos e estão ali só para mostrar a interface. Use por sua conta e risco.

## Licença

MIT, veja [LICENSE](LICENSE). O que veio de outros projetos está em [LICENCAS.txt](LICENCAS.txt). Contribuições são
bem-vindas: abra uma issue ou pull request.
