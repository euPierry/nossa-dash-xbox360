# Comunidade: salas, chat e servidores

Objetivo: a parte online "igual console novo" (salas, chat, amigos, lista de servidores), inspirada na Series360,
**sem nenhum servidor nosso**. Tudo usa serviços públicos que já existem.

## 1. Aba Comunidade (lista do GitHub)

- Arquivo `comunidade.txt` na raiz deste repositório: servidores e comunidades (nome, tipo, descrição, jogos, site,
  Discord) e em que rede fica o chat. O formato está explicado no começo do arquivo.
- A dash baixa pelo mesmo HTTPS da atualização (`update.c`), guarda uma cópia em `NossaDash\comunidade.json` e usa a
  cópia quando estiver sem internet.
- Servidor novo entra editando o arquivo, sem lançar versão nova.

## 2. Chat e salas (rede IRC pública)

O console conecta direto numa rede IRC pública com TLS (porta 6697, usando o mbedtls que a atualização já usa).

| No console | No IRC |
|---|---|
| Chat geral | canal `#nossadash` |
| Sala | canal `#nossadash-<nome>`, com o nome no assunto; a lista vem do `LIST #nossadash*` |
| Party / sala privada | canal com senha (`+k`), convite por mensagem, pelo menu da pessoa no Chat ou em Amigos |
| Mensagem para alguém | `PRIVMSG`; quem recebe vê um aviso em qualquer tela, e a conversa fica na aba Salas |
| Amigos online | `MONITOR` com os nomes salvos em `NossaDash\amigos.txt` |
| Gamertag | apelido = nome do perfil escolhido, com sufixo se já estiver em uso |

- Teclado na tela (o mesmo de "editar jogo"). Teclado USB ainda não.
- Bloquear e silenciar pessoas, guardado em `NossaDash\bloqueados.txt`.
- Vem **desligado**: na primeira vez a tela avisa que o chat é público e só conecta com A. Depois entra sozinho ao
  abrir a Comunidade; dá para desligar em Configurações > Rede e FTP.
- O chat só existe enquanto a dash está aberta: ao abrir um jogo, a dash fecha e sai da rede.

## 3. Jogar online nas salas

Conversar não basta para jogar junto: o system link precisa de alguém que leve os pacotes de um console ao outro.

- **Opção A: LiNK do XboxUnity** (o que a Series360 usa). O servidor é do XboxUnity; cada um precisa de conta e chave
  de API. O protocolo não é documentado: antes de prometer, é preciso estudar como o Aurora fala com ele.
- **Opção B: direto entre consoles.** A sala no IRC serve só para combinar; um plugin manda os pacotes do system link
  direto para o IP do outro (UPnP para abrir a porta). Sem servidor nenhum, mas cada jogador da sala vê o IP dos
  outros, e não funciona em toda rede (CGNAT).

## 4. Voz nas salas e na party

Y no Chat de uma sala ou party abre o menu da voz: entrar, fechar o microfone, sair. Só com a dash aberta; ao abrir um
jogo a voz desliga. No Geral não tem, de propósito (veja o endereço de internet, abaixo).

- **Sem servidor nosso.** O som vai por UDP direto de um console para o outro, até oito pessoas. O chat serve só para
  combinar: quem entra manda `NDVOZ ?` na sala, e os consoles trocam em mensagem privada o endereço, um número e uma senha
  sorteada na hora. Nenhum som passa pelo IRC.
- **Endereço.** Para saber como aparece na internet, o console pergunta a dois servidores públicos de STUN (Cloudflare e
  Google). Eles não recebem som.
- **Privacidade.** Cada pacote vai cifrado (AES-128-GCM) com a senha de quem fala. Quem está na sala pode ver o endereço de
  internet de quem está na voz: a tela avisa antes de entrar. Bloqueados não recebem o endereço nem são ouvidos.
- **Nem toda internet liga.** Os dois roteadores precisam deixar passar. Se um deles troca de porta a cada destino (comum em
  algumas operadoras e no 4G/5G), a ligação com aquela pessoa pode não fechar: ela fica com o fone amarelo na lista. Resolver
  todos os casos exigiria um servidor repassando o som.
- **Som.** 16 kHz, um canal, IMA ADPCM em quadros de 20 ms (`sound.c`), uns 90 kbit/s para cada pessoa que ouve e só
  enquanto alguém fala. Sai no headset ligado no controle pelo AnyLink 360 (abaixo); com outro headset, na TV.
- **Microfone** (`headset.c`): pelas funções `XamVoice*` do console, no jeito que o xenia-edge descreve. **Falta conferir num
  console.** O `dash.log` guarda o primeiro pacote e o formato que o microfone entregou.
- **Headset em controle de Xbox One ou Series.** Com o plugin [AnyLink 360](https://github.com/Tupapa2712/AnyLink360) a partir
  da 3.0, o controle ligado **por cabo USB** com um headset na entrada de 3,5 mm aparece para a dash como um headset de Xbox 360,
  e a dash fala e ouve por ele. Pelo código do AnyLink 5.3 (dez/2026), o que não leva microfone até a dash:
  - DualSense: só som, só por cabo, e desligado de fábrica no plugin; o microfone é pulado de propósito, porque derrubava o USB.
  - Controle por Bluetooth: só os botões. O DualSense manda e recebe som por Bluetooth em pacotes Opus dentro dos relatórios
    dele (0x31 e 0x36), e o AnyLink não os lê nem deixa outro programa usar a ligação.
  - Fone Bluetooth: som sim. O código tem um lugar para o microfone (HFP), mas nada o liga: `OnScoRxPcm8k` nunca é chamada.
  - Headset USB: som sim; o microfone fica só dentro do plugin.
- **Controle de PS5 por cabo** (`plugins/voz-ps5`, **não testado num console**). Plugin nosso, GPL-3.0, que pede ao console só
  as interfaces de som do DualSense; os botões continuam com o AnyLink. A dash e ele dividem uma memória (`canal.h`) em 16 kHz.
  - O som do controle só liga com a voz aberta, e solta um segundo depois. Primeiro o microfone; o fone, só depois de meio
    segundo de microfone bom.
  - Com `ds4_audio_enabled=1` no AnyLink os dois disputam o som: deixar desligado, como vem de fábrica.
  - O DualSense é USB 2.0 rápido e cai no controlador EHCI; o AmpJack só conferiu som pelo OHCI. Lido no kernel 17559 do
    console (2026-12-27): no EHCI cada posição do pedido é um microquadro (1/8 de ms), o quinto argumento da abertura é pacotes
    por microquadro (1, não o bInterval 4), o endpoint guarda 16 ms, e o resultado cabe em 48 posições na pilha do kernel. Um
    pedido maior que 48 corrompe a pilha. O plugin manda blocos de 32 posições (4 ms), um pacote a cada 8.
  - Teste em duas etapas. Sem `NossaDash\voz-ps5-ligar.txt` ele só copia o trecho do kernel que cuida do USB para `voz-ps5-usb.bin` e
    sai, para conferir a dúvida acima antes. Com o arquivo, atende o controle e anota tudo em `voz-ps5.log`.
  - Para tirar: apagar a linha dele do `plugins.txt` e reiniciar. Nada é gravado na flash.
- **Controle de PS5 por Bluetooth** (`plugins/voz-bt`, **não testado num console**). Plugin nosso, GPL-3.0. O AnyLink continua
  dono do adaptador e dos botões; o nosso troca, na memória dele, o endereço da chamada `UsbdQueueAsyncTransfer` do kernel por
  uma função que olha o que passa. Nada muda nos arquivos do AnyLink, e reiniciar desfaz.
  - Acha o controle pelo primeiro relatório 0x31 que o AnyLink manda a ele. Para provocar um, a dash pede uma vibração de força
    zero por segundo até achar. Um controle por vez.
  - Os pacotes do microfone são tirados do caminho antes de o AnyLink os ler como botões. O som vai no relatório 0x36, em dois
    pedaços de até 304 bytes, e no máximo dois ou três pacotes nossos ficam com o adaptador. As confirmações dos nossos pacotes
    saem da conta que o AnyLink recebe.
  - Quem abre e fecha o Opus é a dash (`pad_codec.c`, libopus 1.5.2): plugin não pode usar ponto flutuante. O controle gasta um
    quadro de 10 ms a cada 10,67 ms, então o som vai a 45 mil amostras por segundo.
  - Com fone na entrada de 3,5 mm, sai nele; sem fone, no alto-falante do controle. Fechada a voz, desliga em um segundo.
  - O AnyLink 3.1.4 do console de teste é fechado; o desenho segue o código da 3.0 e da 4.0. O plugin só entra se achar as três
    chamadas do kernel lado a lado na memória dele, e anota em `voz-bt.log`.
  - Para tirar: apagar a linha dele do `plugins.txt` e reiniciar.

## Andamento

1. Aba Comunidade: **feito** (`community.c`, `comunidade.txt`).
2. Chat, salas, party, amigos e bloqueio no IRC: **feito** (`chat.c`, `community.inc`). O processamento das mensagens
   foi testado no PC com mensagens de exemplo; a conexão de verdade só no console.
3. Jogar online: **ainda não**. O que se sabe do LiNK (dez/2026):
   - É do Team Phoenix (o mesmo do Aurora), fechado; o protocolo e a API do XboxUnity não são documentados em lugar
     nenhum. Usar seria estudar o binário do Aurora e falar com os servidores do XboxUnity sem permissão deles.
   - Ele funciona com um plugin que intercepta o System Link do jogo enquanto o jogo roda (portas 3071 e 3072). A
     opção B precisa da mesma coisa: um plugin nosso que pega os pacotes da porta 3074 e manda para os outros.
   - Até lá, o XLink Kai (na lista) já leva o System Link do 360 pela internet, com um PC ou Raspberry Pi em casa.
     A sala no chat serve para combinar a partida.

4. Voz: **escrita, falta o console** (`voice.c`, `sound.c`, `headset.c`). Testada no PC com três programas em duas redes
   separadas por NAT; o microfone e o som da TV só o console responde.

## No GitHub

- O canal `#nossadash` no Libera.Chat está registrado (dono: Pierry). Para outro canal: entre com um cliente de PC, registre o apelido no NickServ
  e o canal no ChanServ (`/msg ChanServ REGISTER #nossadash`). Assim o dono do canal pode tirar quem bagunçar.
- Para mudar a lista: edite `comunidade.txt` na branch `main`.

## Riscos

- Rede IRC pública: a rede pode limitar muitas conexões do mesmo IP e tem regras próprias; o canal precisa de
  moderadores (o Pierry e quem ele escolher).
- Sem console extra para testar, chat e salas só serão testados de verdade quando duas pessoas usarem ao mesmo tempo.
