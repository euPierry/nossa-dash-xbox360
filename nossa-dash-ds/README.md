# Nossa Dash para Nintendo DS

A mesma dash do Xbox 360, refeita para as duas telas do DS: a de cima mostra a arte do jogo e a de baixo é onde se escolhe,
com os botões ou com a caneta. Em testes: funciona no emulador melonDS e ainda não foi confirmada num console.

![Os nove estilos](telas/estilos.jpg)

![Biblioteca, detalhes, capas, temas e configurações](telas/paginas.jpg)

## O que tem

- Os nove estilos do 360: Tahoe, SteamOS, PS5, Xbox Series, Switch 2, Catálogo, Xbox 360, Painéis e Estante
- Temas da comunidade, no mesmo formato da pasta [temas](../temas)
- Capas prontas de 5.769 caixas de DS num arquivo só: a de cada jogo aparece sozinha, e dá para procurar outra pelo nome
- Mais jeitos de ter imagens: a pasta `Capas` do cartão, o "Baixar capas" no computador e o Wi-Fi, com um Raspberry Pi
- Biblioteca com recentes, favoritos e mais abertos, detalhes, nome, categoria, capa e fundo editáveis, jogos ocultos
- Perfis, cada um com seu estilo e seus favoritos
- Arquivos do cartão, pastas de jogos, teste de botões, brilho, desempenho na tela
- Cópia do cartucho de GBA para o cartão SD
- Abre programas feitos em casa e volta para a dash quando eles terminam. Os jogos abrem pelo
  [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap)

Ficou de fora o que depende da internet: Comunidade, Loja, FTP e atualização. O Wi-Fi do DS só serve para as capas, e a parte do
Raspberry ([cartao/NossaDash/raspberry](cartao/NossaDash/raspberry)) ainda não foi testada num de verdade.

## Instalar

O passo a passo está em [cartao/LEIA-ME.txt](cartao/LEIA-ME.txt).

## Compilar

Só precisa do Docker:

```sh
./compilar.sh          # nossa-dash.nds e wifi-nds.nds
./partida.sh saida      # _DSMENU.DAT que abre a dash ao ligar, para R4 da família R4iLS (guarde o original antes)
./pacote.sh pacote     # a pasta pronta para copiar para o cartão
```

O arquivo das capas prontas tem 135 MB e não fica no repositório: `python3 ferramentas/gerar_capas.py baixadas
cartao/NossaDash/sistema/capas.dat` baixa as imagens e monta, antes do `pacote.sh`. Sem ele, a dash funciona igual, só sem as capas prontas.

`sh pc/compilar.sh ensaio` compila a dash para o PC. O `ensaio` usa uma pasta no lugar do cartão, recebe os botões por texto e
grava as telas em imagens; é assim que `ferramentas/previas.py` refaz as prévias dos temas.

| Pasta | O que é |
|---|---|
| `fonte` | A dash: desenho, telas, dados. Não depende do DS |
| `ds` | O que é do console: telas, botões, cartão, abrir programas e voltar |
| `wifi` | O programa que busca as capas no Raspberry, aberto pela dash |
| `pc` | O ensaio no PC |
| `cartao` | O que vai para o cartão SD |
| `ferramentas` | Geram as letras, as prévias, a lista de nomes das capas e o arquivo das capas prontas |
