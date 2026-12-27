# Loja: onde parou e como continuar

Pedido: varrer o GitHub e pôr na Loja todo port, emulador e programa de Xbox 360 que abre pela dash e pode ser distribuído.
A varredura terminou (7.000 projetos vistos, uns 970 com pacotes abertos no Actions). **A lista nova ainda não foi escrita:
`ports.txt` continua com os 8 itens de antes**, agora com `grupo`.

## Pronto no código
- Lista de até 256 itens, só com as artes que a tela pede (`ports.c`), e tipo `programa`.
- Loja com a aba Programas e a grade: BAIXO na fila abre "Ver todos", com categorias e busca (START). `shop.inc`, `main.c`, `community.inc`.
- Campo `dentro`: instala só uma pasta do zip (`package.c`, com teste em `nossa-dash/testes`).
- Para outras telas: `shop_picks`, `shop_pick_draw`, `shop_pick_name` (`shop.inc`) e `open_shop_at` (`main.c`). Ainda sem uso.

## Falta
1. Escrever os itens em `ports.txt` e subir `lista`. `candidatos.json` tem endereço, tamanho, tamanho aberto e SHA-256. O campo
   `aberto` vale o pacote inteiro: com `dentro`, conte só a pasta. `tools/loja.py conferir` diz o número certo quando erra.
2. `artes/<id>.jpg` (larga) e `artes/<id>_capa.jpg` (em pé, 3:4), até 400 KB, feitas com imagens de cada projeto. Sem elas o `conferir` falha.
3. Olhar os nomes de todos os arquivos dos pacotes escolhidos e recusar os que trouxerem BIOS, ROM ou jogo.
4. Testar no Xbox. Nada foi aberto por nós num console.
5. Apagar os temporários: este arquivo, `loja/candidatos.json`, `tools/espiar.py`, `tools/candidatos.txt`, `.github/workflows/espiar.yml`.

Regras do pacote: só `.zip` (métodos 0 e 8) ou `.xex` solto; nomes de até 42 letras em TODAS as entradas do zip. Escolha `pasta`
com o nome do `.xex` quando ele não for `default.xex`, senão a biblioteca não o lista.

## Entram
Ports que usam o jogo da pessoa (os feitos de código descompilado levam `origem = descompilado`):
3Shipsty, Warwing, warthog-360, leon360, SMAS-Xbox-360, ProjectMidas-360, TalkingCap-xenon, sonic3air-xbox360, xray_x360,
starship-xenon, dusklight-xenon, ctr360, Dino-Block-Stacker, tsukihime-x360, DXEngine, TeamForever (Sonic 1 e 2), sonic-r-xbox360,
cvs2-naomi-dc, bt3xbx, Killer-Box-360, e de wanszai: Sega-Rally-Championship-1995, Ridge-Racer-Collection, DaytonaUSA2, Scud-Race.

Completos e livres: xvy, IKEMEN-GO-360, NeonKlein, 360rdle, e os que já estavam.

Emuladores: HarissaDC, HarissaCube, Salvia, Laika64, fce360-enhanced, snes360-enhanced, my-psp360, AdvanXe360, Amiga360, DOSXBox360,
FBANext360, MAME360, OpenBOR360, ScummVM360, Virtua-Fighter e Virtua-Racing de wanszai.

Programas: multiplex360, PlexBOX, JellyX360, NuvioXbox360, TubeBox360, tube360, tube360-ultra, XenonNow, opennow360, moonlight360,
MoonX360-GPU, gpu-player-360, Som360, ym360, Celestrino360, Xtune360, IPTV360Player, ShmeesMediaCenter, 360DVD, X360Gram,
xenon-netsurf, 360AI, xqbittorrent, xsyncthing, Se7enZip, hxeditor, kilo-360, kleinpaynt360, OmniConvert360, GODify, 360Health,
360DiscScan, TimeFixer, Lightshow-v3, XNotify-Tweaks, Controller-Workshop, Olympus360, blender-2.26, thermal-manager, Blue360,
AnyLink360, CollectionUi, FastFTP360, XeFTP, AsciiScreensaver360, Aurovexel, GOD-Unlocker.

Em dúvida: XenoSplat e efootball36027 (vistos só no fim), NetXbox ("ainda não está pronto"), PPSSPP-X360 (antigo), emuladores-360 (só a parte da Sega é nova).

## Ficam fora
- Trazem o jogo comercial ou partes dele: Super-Mario-64-HD, SUPER-MARIO-BROS-3, GTA LCS/VCS, MinecraftLCE, clover360, batrider360,
  ibara360, ucn360, Alien Trilogy, Barnyard, blue-archive-64 (personagens de outro jogo), SonusGUI (sons de jogos), Sonic Utopia e Sonic Chaos.
- O próprio programa comercial traduzido: MajorasMask360, NSMBW360, VCS360, DKC360, Daytona e Sega Rally de MDashK.
- Trazem BIOS: 3Dox360, PCSXr360.
- A pessoa precisa montar num PC: spire360, cuphead360, isaac360, crab360, journey360, love360, pixel-gun-360.
- Só em .rar: GXPlus360, XbPaprium. Arquivo que muda a cada compilação (o SHA-256 quebra): WeatherGuru360, HealthCoachKinect360, Action360.
- Não abrem pela dash: plugins do DashLaunch, exploits, ferramentas de PC, projetos em libxenon/ELF.
- Outras dashboards e lojas, trainers, cópias de projetos que já entram, e os que não têm arquivo publicado (KI-X360, zelda3, AvP, Diddy Kong Racing, F-Zero X...).
