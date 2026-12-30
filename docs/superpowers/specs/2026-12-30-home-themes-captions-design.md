# Home, temas, legendas e ajustes do editor

Pedido por Deuzivan em 2026-12-30. Escrito em português para a aprovação dele.

## Por quê

Editar vídeos curtos mais rápido, com menos poluição nas listas e com a cara de cada pessoa, antes de publicar o app.

## Decidido por Deuzivan

- Home com barra embaixo: Projects de um lado, círculo no meio, Settings do outro. O formato é escolhido ao tocar no círculo.
- Estilos de legenda que só mudam a cor são juntados: um por efeito.
- As legendas ganham **ajustes sobre os efeitos que já existem**. Marcação e movimento continuam no mesmo efeito.
- Temas novos vêm do projeto core-theme.

O resto deste documento é proposta minha, para ele corrigir.

## Objetivos

1. **Marcações.** As linhas das marcações e a guia de encaixe terminam na borda da coluna da esquerda. Uma marca atrás da coluna não aparece nem recebe toque.
2. **Barra de ferramentas.** Lembra onde parou: uma posição para a barra do projeto e uma para cada tipo de camada. Vale enquanto o editor está aberto.
3. **Auto beat.** Um só nome e um só painel. Com um áudio selecionado, "Beats" vira "Auto beat" e escuta só aquele áudio; sem seleção, escuta a música toda, como hoje. As marcas ficam na linha do tempo do projeto. "Clear marks" também apaga as batidas antigas guardadas nos áudios. Se a música for movida depois, é preciso procurar as batidas de novo.
4. **Home.**

```
 Kortavo                    [abrir]
 Continue
 ┌──────────────────────────────┐
 │        último projeto        │
 └──────────────────────────────┘
 Other projects
 ┌─────────────┐ ┌─────────────┐
 └─────────────┘ └─────────────┘
               ╭───╮
  Projects     │ + │     Settings
               ╰───╯
```

   - O círculo abre um cartão logo acima da barra: "Igual ao primeiro vídeo" e os 8 formatos, cada um com o lugar a que serve. Um toque cria o projeto. A última escolha vem destacada. Tocar fora ou Voltar fecha.
   - Abrir um arquivo .kortavo vira um ícone no topo, à direita. Com a lista vazia, há também um botão com texto no meio da tela.
   - A escolha fica guardada no projeto. O primeiro vídeo só muda o formato se foi escolhido "Igual ao primeiro vídeo". Trocar o formato no editor também desliga isso.
   - A parte "New projects" sai de Settings, porque a escolha passou para o círculo.
5. **Temas.** Os 10 atuais ficam, e entram os 44 do core-theme, em grupos com título: Kortavo, Core, Black, IR, Blood e Abyss. Os nomes que já existem no app (Midnight, Ocean, Rose) aparecem como "Core Midnight" e assim por diante. A escolha já salva continua valendo.
6. **Marcação das legendas.** Na aba Words, abaixo da cor, aparecem os ajustes que servem ao efeito escolhido:

| Efeito | Cantos | Tamanho | Espessura |
|---|---|---|---|
| Box, Box tilt, Pill, Pill jump, Block slide | sim | sim | |
| Frame | sim | sim | sim |
| Underline | sim | | sim |
| Highlighter | sim | sim | |

   - Cantos vão de reto a redondo. Os estilos prontos passam a usar cantos quase retos; só um continua em pílula.
   - Os ajustes valem para todas as legendas, como os outros estilos.
7. **Estilos prontos.** Os 58 da palavra falada viram 17, um para cada efeito que eles usam. O estilo "Marker", da lista comum, sai porque é o mesmo Box em roxo. Entram 8 efeitos novos, cada um com seu estilo pronto:

| Novo | O que se vê |
|---|---|
| Block slide | o bloco desliza de uma palavra para a próxima |
| Impact | a palavra cai grande e treme ao bater |
| Glitch | a palavra falha e se divide em duas cores |
| Ripple | as letras da palavra sobem em onda |
| Typing | as letras aparecem enquanto a palavra é dita |
| Flip | a palavra vira como uma placa |
| Heartbeat | a palavra pulsa duas vezes |
| Rise and fall | a palavra dita sobe, as já ditas descem e apagam |

   Entram também 8 estilos prontos para textos comuns, feitos com entradas que o app já tem e ainda não usa em nenhum estilo pronto.

## Fora deste trabalho

- Escolher marcação e movimento separadamente.
- Abrir temas pelo celular, e temas claros novos (o core-theme só tem escuros).
- Lembrar a posição das listas dentro dos painéis.

## O que não pode acontecer

- Um projeto salvo mudar de aparência. Estilos prontos são copiados para o texto, então juntar a lista não mexe neles. Os ajustes novos têm o valor "como o efeito desenha", que é o usado quando o arquivo não os traz.
- A lista de estilos voltar a ter dois que só mudam a cor.
- A prévia ficar mais lenta tocando.

## Abordagens consideradas

- **Peças que se combinam:** marcação, movimento e cor como escolhas separadas. Mais livre, porém refaz como o efeito é guardado. Era a minha recomendação.
- **Peças e temas vindos do celular:** a anterior, mais abrir um arquivo de tema no app. A mais trabalhosa.
- **Ajustes sobre o que existe:** controles nos efeitos atuais. Mais rápida e menos arriscada; marcação e movimento seguem presos. **Escolhida por Deuzivan.**

## Notas para a construção

- Linha do tempo: `ui/timeline_view.cpp`, `drawMarkers` e a guia em `draw`. Barra: `ui/tool_bar.cpp`, onde `scroll_` é zerado a cada troca de seleção.
- Home: a barra antiga está no commit anterior a `29cfb63`. "Igual ao primeiro vídeo" é um campo do projeto e substitui a preferência `formatOfFirst` em `studio/importer.cpp`.
- Temas: um arquivo por família em `ui/themes/`, uma linha por tema, e um só ponto que monta a paleta. Do core-theme: fundo `bg`, superfície `bg_1`, elevado `bg_3`, linha `line_nr`, textos `fg_3`, `fg_2` e `fg`, destaque `teal` (lá, o destaque da interface), perigo `red`. A cor sobre o destaque é a mais legível entre `bg` e branco. O teste de leitura atual vale para todos; se um não passar, ajusta-se o tom, não o teste.
- Efeitos: novos valores no fim de `Karaoke`, em `render/spoken.cpp`; o desenho da marca está em `platform/text_artist.cpp`. O texto é redesenhado quando a palavra muda, então Block slide e Typing avançam em poucos passos por palavra, como "Letter fill" já faz por letra.
- Testes primeiro: marca atrás da coluna, posição da barra, formato escolhido que o vídeo não troca, projeto antigo igual, um estilo por efeito, leitura de todos os temas.

## Ordem

1. Marcações, barra de ferramentas e auto beat. 2. Home. 3. Temas. 4. Legendas. Cada etapa é testada e vai direto para a main.
