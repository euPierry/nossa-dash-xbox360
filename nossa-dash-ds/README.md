# Nossa Dash para Nintendo DS

A mesma dash do Xbox 360, refeita para as duas telas do DS: a de cima mostra a arte do jogo e a de baixo é onde se escolhe,
com os botões ou com a caneta. Em testes: funciona no emulador melonDS e ainda não foi confirmada num console.

![Os nove estilos](telas/estilos.jpg)

![Biblioteca, detalhes, capas, temas e configurações](telas/paginas.jpg)

## O que tem

- Os nove estilos do 360: Tahoe, SteamOS, PS5, Xbox Series, Switch 2, Catálogo, Xbox 360, Painéis e Estante
- Temas da comunidade, no mesmo formato da pasta [temas](../temas)
- Capas, fundos e prints. O "Baixar capas" do pacote baixa tudo pelo computador, e a pasta `Capas` do cartão guarda imagens
  para escolher na própria dash
- Biblioteca com recentes, favoritos e mais abertos, detalhes, nome, categoria, capa e fundo editáveis, jogos ocultos
- Perfis, cada um com seu estilo e seus favoritos
- Arquivos do cartão, pastas de jogos, teste de botões, brilho, desempenho na tela
- Cópia do cartucho de GBA para o cartão SD
- Abre programas feitos em casa e volta para a dash quando eles terminam. Os jogos abrem pelo
  [nds-bootstrap](https://github.com/DS-Homebrew/nds-bootstrap)

Ficou de fora o que depende de rede: Comunidade, Loja, FTP e atualização pela internet.

## Instalar

O passo a passo está em [cartao/LEIA-ME.txt](cartao/LEIA-ME.txt).

## Compilar

Só precisa do Docker:

```sh
./compilar.sh          # nossa-dash.nds
./pacote.sh pacote     # a pasta pronta para copiar para o cartão
```

`sh pc/compilar.sh ensaio` compila a dash para o PC. O `ensaio` usa uma pasta no lugar do cartão, recebe os botões por texto e
grava as telas em imagens; é assim que `ferramentas/previas.py` refaz as prévias dos temas.

| Pasta | O que é |
|---|---|
| `fonte` | A dash: desenho, telas, dados. Não depende do DS |
| `ds` | O que é do console: telas, botões, cartão, abrir programas e voltar |
| `pc` | O ensaio no PC |
| `cartao` | O que vai para o cartão SD |
| `ferramentas` | Geram as letras, as prévias e a lista de nomes das capas |
