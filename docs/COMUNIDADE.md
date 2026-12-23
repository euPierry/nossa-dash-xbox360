# Comunidade: salas, chat e servidores (plano)

Objetivo: a parte online "igual console novo" (salas, chat, amigos, lista de servidores), inspirada na Series360,
**sem nenhum servidor nosso**. Tudo usa serviços públicos que já existem.

## 1. Aba Comunidade (lista do GitHub)

- Arquivo `comunidade.json` na raiz deste repositório: servidores e comunidades (nome, descrição, site, Discord,
  jogos, idioma).
- A dash baixa pelo mesmo HTTPS da atualização (`update.c`), guarda uma cópia em `NossaDash\comunidade.json` e usa a
  cópia quando estiver sem internet.
- Servidor novo entra editando o arquivo, sem lançar versão nova.

## 2. Chat e salas (rede IRC pública)

O console conecta direto numa rede IRC pública com TLS (porta 6697, usando o mbedtls que a atualização já usa).

| No console | No IRC |
|---|---|
| Chat geral | canal `#nossadash` |
| Sala de um jogo | canal `#nossadash-<TitleID>`; a lista de salas vem do `LIST #nossadash-*` |
| Party / sala privada | canal com senha (`+k`), convite por mensagem |
| Mensagem para alguém | `PRIVMSG` |
| Amigos online | `MONITOR` com os nomes salvos em `NossaDash\amigos.txt` |
| Gamertag | apelido = nome do perfil escolhido, com sufixo se já estiver em uso |

- Teclado na tela (o mesmo de "editar jogo") e teclado USB.
- Bloquear e silenciar pessoas, guardado em `NossaDash\bloqueados.txt`.
- Vem **desligado**: o usuário liga em Configurações > Comunidade e vê um aviso de que o chat é público.
- O chat só existe enquanto a dash está aberta: ao abrir um jogo, a dash fecha e sai da rede.

## 3. Jogar online nas salas

Conversar não basta para jogar junto: o system link precisa de alguém que leve os pacotes de um console ao outro.

- **Opção A: LiNK do XboxUnity** (o que a Series360 usa). O servidor é do XboxUnity; cada um precisa de conta e chave
  de API. O protocolo não é documentado: antes de prometer, é preciso estudar como o Aurora fala com ele.
- **Opção B: direto entre consoles.** A sala no IRC serve só para combinar; um plugin manda os pacotes do system link
  direto para o IP do outro (UPnP para abrir a porta). Sem servidor nenhum, mas cada jogador da sala vê o IP dos
  outros, e não funciona em toda rede (CGNAT).

## Ordem

1. Aba Comunidade.
2. Chat e salas no IRC.
3. Jogar online: investigar A; se não der, fazer B.

## Riscos

- Rede IRC pública: a rede pode limitar muitas conexões do mesmo IP e tem regras próprias; o canal precisa de
  moderadores (o Pierry e quem ele escolher).
- Sem console extra para testar, chat e salas só serão testados de verdade quando duas pessoas usarem ao mesmo tempo.
