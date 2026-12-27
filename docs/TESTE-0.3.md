# Roteiro de teste da 0.3

Para duas pessoas, **A** e **B**, cada uma com seu Xbox, conectado à internet. Combinem por telefone ou WhatsApp.
Se só houver um console, B pode usar o PC em <https://web.libera.chat>, canal `#nossadash`; nesse caso pule a parte 3.

Se algo falhar, anote o número do passo, o que apareceu na tela e tire uma foto.

## Preparar

1. No GitHub, abra Actions, a execução mais recente do pull request da 0.3 e baixe o arquivo `dash` (precisa estar logado).
2. Nos dois consoles, guarde uma cópia da `NossaDash\dash.xex` atual e ponha a nova no lugar.
3. Copie o `comunidade.txt` do repositório para a pasta `NossaDash`. Só é preciso antes do merge: até lá o endereço da
   lista na `main` dá 404, e a dash usa essa cópia.
4. Abra a dash. Em Configurações > Sobre deve aparecer **0.3**.

## 1. Entrar e conversar

| # | Quem | Faça | Deve acontecer |
|---|---|---|---|
| 1 | A e B | BACK, Comunidade | A aba Servidores mostra XLink Kai e XboxUnity |
| 2 | A e B | RB até Chat, A para entrar | Bolinha verde e seu apelido no alto, à direita. Se os dois nomes forem iguais, um ganha um número |
| 3 | A e B | Olhe a lista à direita | Os dois aparecem em "Na sala" |
| 4 | A | A, escreva "Olá, tudo bem?", START | B vê a mensagem, com o apelido de A e o acento certo |
| 5 | B | Responda com um texto de umas três linhas | A lê o texto inteiro, sem cortar palavra |
| 6 | A | Direita, escolha B, A, Mandar mensagem, e escreva | Abre "Conversa com B" |
| 7 | B | Direita, escolha A, A, Mandar mensagem | A mensagem de A está lá e não aparece no Geral. O aviso de mensagem nova é testado na parte 8 |

## 2. Salas, amigos e bloqueio

| # | Quem | Faça | Deve acontecer |
|---|---|---|---|
| 8 | A | Aba Salas, X, nome "Futebol do Zé", START | Entra na sala nova |
| 9 | B | Aba Salas, espere até 30 segundos | A sala aparece com o nome certo; A entra nela e os dois conversam |
| 10 | B | No Chat dessa sala, X | Volta ao Geral e some da lista de A |
| 11 | A | No Geral, menu de B, Adicionar aos amigos; aba Amigos | B aparece como Online |
| 12 | B | Configurações > Rede e FTP, desligue Chat da comunidade | Na aba Amigos de A, B fica Offline |
| 13 | B | Ligue de novo e abra a Comunidade | Conecta sozinho e volta a Online para A |
| 14 | A | Menu de B, Bloquear; B escreve no Geral | A não vê a mensagem. Depois desbloqueie: as próximas aparecem |

## 3. Party

| # | Quem | Faça | Deve acontecer |
|---|---|---|---|
| 15 | A | No Geral, menu de B, Criar party e convidar | A vai para a Party; B recebe o aviso do convite |
| 16 | B | Comunidade, Y | Entra na Party e os dois conversam |
| 17 | B | X na Party, depois aba Salas | Sai, e a Party não aparece na lista |

## 4. Correções pendentes

Só faça depois que os pull requests [#1](https://github.com/euPierry/nossa-dash-xbox360/pull/1) (botão B) e
[#4](https://github.com/euPierry/nossa-dash-xbox360/pull/4) (reconexão e fila de envio) entrarem na branch `comunidade`.
Sem eles, estes passos falham.

Nos passos 20 e 21, deixe a rede fora por uns 5 minutos. O chat pode levar até 4 minutos para mostrar "Chat fora do ar".
A partir daí ele tenta voltar a cada 15 segundos, por 10 minutos; depois disso desiste e a party se perde.

| # | Correção | Faça | Deve acontecer |
|---|---|---|---|
| 18 | Botão B **[pendente]** | No Chat, abra e feche o teclado, depois aperte B | Sai da Comunidade para a tela anterior |
| 19 | Botão B **[pendente]** | Abra o menu de alguém, Cancelar, depois B até sair | Igual ao passo 18 |
| 20 | Volta à party **[pendente]** | A e B numa party. A tira o cabo de rede, espera uns 5 minutos e põe de volta | Em até um minuto, A volta sozinho ao Geral e à party, sem convite novo, e os dois conversam nela |
| 21 | Senha da party **[pendente]** | A e B numa party. Os dois tiram o cabo juntos, esperam uns 5 minutos e põem de volta. Depois façam a conferência abaixo | Os dois voltam à party, e ela continua pedindo senha |
| 22 | Muitos amigos **[pendente]** | Guarde uma cópia do `NossaDash\amigos.txt`. Com a dash fechada, ponha 40 nomes nele, um por linha, com B por último. Entre no chat | Em poucos segundos, B aparece Online na aba Amigos e a aba Salas mostra a lista. No fim, volte o arquivo antigo |

**Conferir a senha no passo 21:** precisa de um PC com um programa de IRC que mostre as mensagens cruas, como o HexChat
(Window > Raw Log), conectado a `irc.libera.chat` e no canal `#nossadash`.

1. Antes da queda, A convida o apelido do PC para a party. No Raw Log aparece `NDPARTY #nossadash-party-... senha`. Anote o
   nome da sala e não entre nela.
2. Depois que A e B voltarem, digite no PC `/join` e o nome da sala, sem a senha. O servidor deve recusar.

## 5. O que faltou testar na 0.2

Basta um console.

| # | Faça | Deve acontecer |
|---|---|---|
| 23 | Ligue dois pendrives, cada um com um jogo diferente em `Games` | Em uns 10 segundos os dois jogos estão na Biblioteca. Configurações > Armazenamento mostra os dois pendrives |
| 24 | Abra um jogo de cada pendrive | Os dois abrem |
| 25 | Marque como favorito um jogo de pendrive, desligue, troque os pendrives de porta e ligue | O jogo continua favorito e abre |
| 26 | Tire um pendrive com a dash aberta | Só os jogos dele somem, sem travar |
| 27 | Com dois perfis no console: ligue Inicialização > Abrir ao ligar e Perfis > Perguntar ao ligar. Desligue e ligue o Xbox | Aparece "Quem está jogando?" |
| 28 | Escolha o perfil que não estava em uso | Entra nele: em Configurações > Perfis aparece o nome certo |
| 29 | Abra um jogo e volte para a dash | A pergunta **não** aparece de novo |

## 6. Fechar

| # | Faça | Deve acontecer |
|---|---|---|
| 30 | Conectado ao chat, abra um jogo | O jogo abre sem travar, e a outra pessoa vê você sair da sala |
| 31 | Volte à dash e abra a Comunidade | Conecta sozinho |

## 7. Catálogo e aviso de atualização

Só depois que os pull requests [#5](https://github.com/euPierry/nossa-dash-xbox360/pull/5) (Catálogo) e
[#7](https://github.com/euPierry/nossa-dash-xbox360/pull/7) (aviso) entrarem na branch `comunidade`. Basta um console.

Em 27/12/2026, os passos 34 e 36 passaram num console, com uma versão de teste que junta os pull requests #1, #2, #4, #5
e #7. Faltam os passos 32, 33 e 35.

| # | Faça | Deve acontecer |
|---|---|---|
| 32 **[pendente]** | Configurações > Aparência, escolha Catálogo e ande pela tela inicial | Está fluido e dá para ler na TV |
| 33 **[pendente]** | Olhe a fila de jogos, os mais abertos e as coleções | Os programas aparecem só na coleção Programas |
| 34 (passou) | Ensaie uma versão nova, como o README explica, e espere uns 15 segundos na tela inicial | Aparece "Tem atualização nova" |
| 35 **[pendente]** | Aperte Agora não e abra a dash de novo | O aviso não volta até o Xbox ser ligado de novo |
| 36 (passou) | Ensaie de novo e aperte Atualizar | A dash baixa, instala e abre sozinha; favoritos e ajustes continuam |

## 8. Mensagem privada e convite em Amigos **[pendente]**

Só depois que o pull request [#8](https://github.com/euPierry/nossa-dash-xbox360/pull/8) entrar na branch `comunidade`.
Os dois conectados ao chat, e B na lista de amigos de A.

| # | Quem | Faça | Deve acontecer |
|---|---|---|---|
| 37 | A e B | A fica na tela inicial da dash; B manda uma mensagem privada para A | A vê "Mensagem de" e o apelido de B, sem abrir a Comunidade |
| 38 | A | Comunidade, aba Salas | A aba mostra "Salas (1)" e a conversa está na lista. Ao abrir, a contagem some |
| 39 | A | Aba Amigos, escolha B, A, Criar party e convidar | Abre um menu, A vai para a Party e B recebe o convite |
| 40 | A e B | B sai do chat; A repete o passo 39 | A vê que B não está no chat agora, e nenhuma party é criada |

## 9. Estilos novos **[pendente]**

Vêm no pull request [#5](https://github.com/euPierry/nossa-dash-xbox360/pull/5), com o Catálogo. Basta um console.
Em 27/12/2026, os três abriram num console com jogos de verdade. Falta ver a fluidez e os textos na TV.

| # | Faça | Deve acontecer |
|---|---|---|
| 41 | Configurações > Aparência, escolha Xbox 360 | LB e RB trocam as abas, e os blocos abrem os jogos, os favoritos e os recentes |
| 42 | Escolha Painéis e ande para os lados | O painel escolhido abre sem engasgar |
| 43 | No Painéis, pare num jogo sem arte de fundo | O texto não encosta na capa |
| 44 | Escolha Estante, ande para os lados e aperte Y | A cor da parede muda com a capa, a caixa abre e nada engasga |
| 45 | Nos três, procure os programas | Aparecem só na área deles |

## Depois do merge e da publicação

| # | Faça | Deve acontecer |
|---|---|---|
| 46 | Apague `NossaDash\comunidade.txt` e abra a Comunidade | A lista de servidores chega da internet |
| 47 | Num console com a 0.2, Configurações > Sobre, procurar atualização | Encontra a 0.3, instala e abre |
