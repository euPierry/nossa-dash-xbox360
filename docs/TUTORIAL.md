# Como instalar a Nossa Dash, passo a passo

Siga na ordem, uma parte de cada vez. Se algo der errado, vá para [Deu problema?](#deu-problema).

![O caminho em 4 partes: baixar, pendrive, Xbox e abrir](tutorial/caminho.png)

## Antes de começar

Você precisa de:

- [ ] Um **Xbox 360 desbloqueado** e **com HD**. Se ele abre o **Aurora** ou o **XeXMenu**, está desbloqueado. Vale qualquer
      um destes desbloqueios:
  - **Por exploit**, sem abrir o console, como o Bad Update e o ABadAvatar. **Funciona!** Leia também
    [o que muda para você](#meu-desbloqueio-é-por-exploit).
  - **RGH ou JTAG**, feito dentro do console.
- [ ] Um **computador** com internet.
- [ ] Um **pendrive** no formato **FAT32**. Quase todo pendrive de até 32 GB já vem assim.

> ⚠️ **Importante:** Em um Xbox 360 comum, sem desbloqueio, a dash não abre. Se você não sabe se o seu é desbloqueado, pergunte a quem
> vendeu ou consertou o console.

> ⚠️ **Cuidado:** Se precisar formatar o pendrive, copie antes o que tem nele. **Formatar apaga tudo.**

## Parte 1: baixar no computador

1. Clique aqui: **[Baixar NossaDash.zip](https://github.com/euPierry/nossa-dash-xbox360/releases/latest/download/NossaDash.zip)**.
2. Abra a pasta **Downloads** e ache o arquivo `NossaDash.zip`.
3. Tire a pasta de dentro do zip:
   - **Windows:** clique com o botão direito no arquivo e escolha **Extrair tudo**.
   - **Mac:** dê dois cliques no arquivo.

✅ **Deu certo se** você achou uma pasta chamada `NossaDash` com o arquivo `dash.xex` dentro.

> ℹ️ **Atenção:** Não use o botão verde **Code** nem os arquivos **Source code**. Eles são para programadores e não abrem no Xbox.

## Parte 2: passar para o pendrive

1. Coloque o pendrive no computador.
2. Copie a pasta `NossaDash` inteira para o pendrive, fora de qualquer outra pasta.
3. Confira com o desenho abaixo. No Windows é comum ficar uma pasta `NossaDash` dentro de outra.
4. Ejete o pendrive e tire do computador.

![Certo: pendrive, pasta NossaDash e dentro dela o dash.xex. Errado: uma pasta NossaDash dentro de outra](tutorial/pasta-certa.png)

✅ **Deu certo se**, ao abrir a pasta `NossaDash` do pendrive, você vê logo o `dash.xex`.

## Parte 3: copiar para o Xbox

Ligue o Xbox e coloque o pendrive nele. Se o seu desbloqueio é por exploit, rode o exploit primeiro. Agora siga **só um** dos dois jeitos: o do programa que você tem.

### Se você usa o Aurora

![No Aurora: marque a pasta com X, copie, mude de lado com RB, abra o Hdd1 e cole](tutorial/copiar-aurora.png)

1. No Aurora, aperte **BACK** e escolha **File Manager** (gerenciador de arquivos). Aparecem dois lados.
2. Em um lado, abra o pendrive. Ele se chama **Usb0**.
3. Pare em cima da pasta `NossaDash` e aperte **X** para marcar.
4. Vá até os ícones ao lado da lista, pare no de **copiar** e aperte **A**.
5. Aperte **RB** para ir ao outro lado e abra o **Hdd1**. Esse é o HD do Xbox.
6. Vá até os ícones, pare no de **colar** e aperte **A**. Se ele perguntar, confirme.
7. Espere terminar. **Não tire o pendrive nem desligue o Xbox agora.**

### Se você usa o XeXMenu

1. Abra o XeXMenu e aperte **RB** até chegar no pendrive, o **Usb0**.
2. Pare em cima da pasta `NossaDash`, aperte **Y** e escolha **Copy** (copiar).
3. Aperte **RB** até chegar no **Hdd1**. Esse é o HD do Xbox.
4. Aperte **Y** e escolha **Paste** (colar).
5. Espere terminar. **Não tire o pendrive nem desligue o Xbox agora.**

✅ **Deu certo se** no **Hdd1** existe a pasta `NossaDash` com o `dash.xex` dentro. O endereço completo é
`Hdd1:\NossaDash\dash.xex`.

## Parte 4: abrir pela primeira vez

1. Ainda no Aurora ou no XeXMenu, entre em **Hdd1** e depois em `NossaDash`.
2. Pare em cima do `dash.xex` e aperte **A**.
3. A dash abre e mostra seis telas. **A** continua, **B** volta, **esquerda e direita** mudam a opção:

| O que aparece | O que fazer |
|---|---|
| **Bem-vindo à Nossa Dash** | Aperte **A** |
| **Escolha o seu estilo** | Vá para os lados até achar o que você gosta e aperte **A** |
| **Baixar capas e prints?** | Deixe em **Sim** se o Xbox tem internet e aperte **A** |
| **Abrir ao ligar o Xbox?** | Escolha **Não** por enquanto e aperte **A** |
| **Ajuste o tamanho da imagem** | Vá para os lados até a moldura aparecer inteira na TV e aperte **A** |
| **Tudo pronto** | Aperte **A** para começar |

![Tela de escolher o estilo](telas/primeira-vez.jpg)

🎉 **Pronto, está instalada!** Tudo o que você escolheu pode ser mudado depois em **Configurações**.

## Meu desbloqueio é por exploit

A Nossa Dash foi feita e testada em um Xbox desbloqueado assim, por software. Você instala igual a todo mundo, com as
partes 1 a 4. Só tem uma diferença: **o desbloqueio some quando o Xbox desliga ou reinicia.** A dash continua no HD, mas só
abre com o Xbox desbloqueado.

**Toda vez que ligar o Xbox:**

1. Rode o exploit, do jeito que você já faz. O ABadAvatar começa sozinho ao ligar.
2. Espere o desbloqueio terminar.
3. Abra `Hdd1:\NossaDash\dash.xex` pelo Aurora ou pelo XeXMenu.

Reiniciar também apaga o desbloqueio. Por isso, se usar **Reiniciar o console** nas Configurações da dash, vai precisar
rodar o exploit de novo.

<details>
<summary><b>Dá para a dash abrir sozinha depois do exploit?</b></summary>

Dá, se o seu exploit usa o **XeUnshackle**, que já traz o DashLaunch. Quem manda é um arquivo chamado `launch.ini`:

- **Ele está no HD (Hdd1)?** Siga [Abrir sozinha quando ligar o Xbox](#abrir-sozinha-quando-ligar-o-xbox).
- **Ele está no pendrive do exploit?** A opção da dash não mexe nele. Faça assim:
  1. Coloque o pendrive no computador e guarde uma cópia do `launch.ini`.
  2. Abra o `launch.ini` no Bloco de Notas e ache a parte `[Paths]`.
  3. Deixe a linha `Default` assim e salve:

     ```ini
     Default = Hdd:\NossaDash\dash.xex
     ```

  4. Coloque o pendrive no Xbox, ligue e rode o exploit.

Com o **FreeMyXe**, que não traz o DashLaunch, abra a dash à mão.

</details>

<details>
<summary><b>Ainda não desbloqueei. Onde aprendo?</b></summary>

Este tutorial só ensina a instalar a dash. O desbloqueio é um projeto de outras pessoas, e o arquivo não vem junto. Leia
tudo nas páginas oficiais antes de começar e, se você é criança, peça ajuda a um adulto:

- [Bad Update](https://github.com/grimdoomer/Xbox360BadUpdate)
- [ABadAvatar](https://github.com/shutterbug2000/ABadAvatar)
- [XeUnshackle](https://github.com/Byrom90/XeUnshackle)

</details>

## Onde colocar os jogos

Coloque cada jogo na pasta dele, dentro de `Hdd1:\Games`. Por exemplo: `Hdd1:\Games\Meu Jogo\default.xex`.

A dash também procura jogos no pendrive e os que já estão instalados no HD. Se um jogo novo não aparecer, vá em
**Configurações > Biblioteca > Procurar jogos de novo**. Se os seus ficam em uma pasta com outro nome, abra
**Configurações > Biblioteca > Pastas de jogos** e aperte **X** em cima dela.

## Baixar jogos e programas na Loja

A Loja tem ports, emuladores, programas e temas. O Xbox precisa estar na internet.

1. Aperte **BACK** para abrir o menu e entre em **Loja**.
2. Escolha um item e aperte **A** para ver a página dele.
3. Se ele pede arquivos de um jogo seu, a página diz quais são e onde colocar. A Loja não baixa jogos comerciais.
4. Mande instalar. Pode escolher vários: eles baixam um atrás do outro. Aperte **X** para tirar um da fila.

Abrir um jogo ou fechar a dash cancela a fila. Os programas são de outras pessoas e não testamos todos: se um não abrir,
aperte o botão Xbox ou desligue o console, e remova o programa pela aba **Instalados**.

## Abrir sozinha quando ligar o Xbox

Faça isto só depois de ver que a dash funciona bem no seu Xbox. Precisa do **DashLaunch**, que muitos consoles
desbloqueados já têm, e da pasta em `Hdd1:\NossaDash`. Se o seu desbloqueio é por exploit, veja antes
[esta parte](#meu-desbloqueio-é-por-exploit).

1. Na dash, aperte **BACK** para abrir o menu e entre em **Configurações > Inicialização**.
2. Pare em **Abrir ao ligar** e aperte **A**. Ela pede para confirmar: aperte **A** de novo.
3. Leia o aviso que aparece. **"Ligado"** quer dizer que deu certo.

> 🛟 **Saída de emergência:** se um dia a dash não abrir, desligue o Xbox e ligue de novo **segurando o RB**. Ele abre a
> tela da Microsoft. Se o seu exploit começa sozinho por um pendrive, você também pode ligar sem o pendrive.

<details>
<summary>Antes o meu Xbox abria direto no Aurora. O que acontece?</summary>

Ele passa a abrir na Nossa Dash. O Aurora continua no HD. Se você desligar a opção depois, o Xbox abre na tela da
Microsoft, e não no Aurora. Para voltar ao Aurora, abra o DashLaunch e escolha o Aurora de novo na opção **Default**. A
dash guarda uma cópia da configuração antiga em `Hdd1:\launch.ini.antes`.

</details>

## Atualizar

**Se a sua é a 0.3 ou mais nova:** quando sair outra versão, aparece um aviso na tela. Escolha **Atualizar** e espere a dash
abrir de novo.

**Se a sua é a 0.2:** vá em **Configurações > Sobre > Atualizar pela internet**. Os estilos novos ficam na **Loja**, no menu,
na aba **Temas**. É de graça.

**Se a sua é mais antiga:** faça as partes 1 a 3 de novo e deixe substituir os arquivos. Seus favoritos continuam. Se você
mudou o arquivo `plugins.txt`, guarde uma cópia do seu antes.

## Deu problema?

<details>
<summary><b>Ontem a dash abria e hoje não abre mais</b></summary>

Se o seu desbloqueio é por exploit, ele sumiu quando o Xbox desligou. Rode o exploit de novo e abra a dash.
[Veja como](#meu-desbloqueio-é-por-exploit).

</details>

<details>
<summary><b>Estou preso na primeira tela e o controle não faz nada</b></summary>

A dash só obedece ao **controle 1**. Olhe a luz em volta do botão Xbox: tem que estar aceso o pedaço **de cima, à
esquerda**.

1. Desligue os outros controles e tire do Xbox os que estiverem no cabo.
2. Desligue o Xbox e ligue de novo usando só um controle.
3. Abra a dash e aperte **A**.

Se a luz já está no lugar certo, veja o próximo item.

</details>

<details>
<summary><b>A dash trava ou fica com a tela preta</b></summary>

1. Segure o botão de ligar do Xbox até ele desligar. Ligue e abra a dash de novo.
2. Se travar outra vez, abra sem os plugins: no pendrive ou no HD, mude o nome do arquivo `plugins.txt`, da pasta
   `NossaDash`, para `plugins-desligado.txt`. Só o filtro do Forza Horizon para de funcionar.
3. Se ela trava só nas telas da primeira vez, crie no computador um arquivo de texto chamado `primeira-vez.txt`, escreva
   qualquer coisa nele e coloque na pasta `NossaDash` do Xbox. A dash pula essas telas e abre direto no início.

Continua travando? [Conte para a gente](#ainda-não-funcionou). Isso ajuda a achar o defeito.

</details>

<details>
<summary><b>A imagem está borrada ou não consigo ler as letras</b></summary>

Ainda não sabemos a causa em todos os casos. Vale tentar:

1. A dash é feita em alta definição (720p). Com o cabo de três pontas coloridas (amarela, branca e vermelha), as letras
   pequenas perdem nitidez. Se a TV e o Xbox tiverem **HDMI**, use HDMI.
2. Na tela da Microsoft, entre nas configurações de tela do console e escolha **720p** ou **1080p**.

Se continuar, [mande uma foto da tela](#ainda-não-funcionou) e diga qual cabo você usa.

</details>

<details>
<summary><b>As bordas da imagem estão cortadas</b></summary>

Vá em **Configurações > Aparência > Tamanho da imagem** e aperte para a esquerda até caber.

</details>

<details>
<summary><b>O Xbox não mostra o pendrive</b></summary>

Tire e coloque de novo, ou tente a outra entrada USB. Se não aparecer, o pendrive pode não estar em **FAT32**. Copie o que
tem nele para o computador, formate em FAT32 e refaça a parte 2.

</details>

<details>
<summary><b>Não acho o dash.xex</b></summary>

Pode ser uma pasta dentro da outra. Entre na segunda pasta `NossaDash`, veja se o `dash.xex` está lá e compare com o
desenho da [parte 2](#parte-2-passar-para-o-pendrive).

</details>

<details>
<summary><b>"Abrir ao ligar" não funciona</b></summary>

| O aviso diz | O que quer dizer |
|---|---|
| dash.xex não está em Hdd1\NossaDash | A pasta está em outro lugar. Refaça a parte 3 |
| Não consegui ler o launch.ini | Falta o DashLaunch, ou a configuração dele não está no HD. Com exploit, [ela pode estar no pendrive](#meu-desbloqueio-é-por-exploit) |
| launch.ini diferente do esperado: nada mudou | Abra o DashLaunch e escolha `Hdd1:\NossaDash\dash.xex` na opção **Default** |

</details>

<details>
<summary><b>Meu Xbox não tem HD</b></summary>

Você pode tentar abrir o `dash.xex` direto do pendrive, pelo Aurora ou pelo XeXMenu. Ainda não testamos assim. Sem HD, os
plugins e a opção **Abrir ao ligar** não funcionam.

</details>

<details>
<summary><b>As capas não aparecem</b></summary>

O Xbox precisa estar na internet. Veja em **Configurações > Rede e FTP** se aparece **Conectada**, e em **Configurações >
Biblioteca** se **Baixar capas e prints** está ligado. Alguns jogos podem não ter capa no servidor. Você também pode
escolher uma imagem sua: na biblioteca, aperte **START** em cima do jogo e escolha **Editar**.

</details>

### Ainda não funcionou?

[Abra um pedido de ajuda aqui](https://github.com/euPierry/nossa-dash-xbox360/issues/new) (precisa de uma conta grátis no
GitHub). Copie as perguntas e responda:

```text
Em qual parte do tutorial parou:
O que aparece na TV (se der, mande uma foto):
Versão da dash:
Desbloqueio (qual exploit, RGH ou JTAG):
Modelo do Xbox (Fat, Slim ou Super Slim) e se tem HD:
Cabo da TV (HDMI ou outro):
Abriu pelo Aurora, pelo XeXMenu ou por outro:
```

## Desinstalar

1. Se você ligou **Abrir ao ligar**, desligue primeiro em **Configurações > Inicialização**.
2. Saia da dash e apague a pasta `Hdd1:\NossaDash` pelo Aurora ou pelo XeXMenu.

Seus jogos não são apagados, porque ficam em outra pasta.

## Palavras difíceis

| Palavra | O que é |
|---|---|
| **Dash** | A tela principal do Xbox, onde você escolhe os jogos |
| **Exploit** | Desbloqueio por programa, sem abrir o console. Some ao desligar. Exemplos: Bad Update e ABadAvatar |
| **RGH / JTAG** | Desbloqueios feitos dentro do console. Continuam depois de desligar |
| **Aurora, XeXMenu** | Programas do Xbox desbloqueado que abrem jogos e mexem em arquivos |
| **DashLaunch** | Programa que decide o que o Xbox abre ao ligar |
| **Hdd1** | O HD do Xbox |
| **Usb0** | O pendrive |
| **.xex** | Um programa do Xbox 360, como o `.exe` do Windows |
| **.zip** | Uma pasta compactada. É preciso extrair antes de usar |

Quer os detalhes técnicos, como FTP e plugins? Estão no [INSTALAR.txt](INSTALAR.txt) e no [README](../README.md).
