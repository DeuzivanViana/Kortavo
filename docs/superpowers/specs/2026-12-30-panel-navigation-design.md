# Voltar entre janelas e a janela de adicionar mídia

Pedido por Deuzivan em 2026-12-30: quando um botão dentro de uma janela abre outra (o estilo da legenda leva a *Animation*), poder
voltar à anterior; e uma janela de adicionar mídia mais discreta e técnica, sem as estrelas do *Create*.

## O que a pessoa vê

- Uma janela aberta a partir de outra tem uma seta à esquerda do título. A seta, e o botão voltar do Android, levam à anterior como ela
  estava: a mesma aba, a mesma rolagem. O ✓ fecha todas.
- *Add media* e *Overlay* são duas linhas, *Import* e *Create*, com ícone de traço, uma linha sobre cada uma e uma seta.

## Como é feito

- `EditorScreen` guarda as janelas cobertas em uma pilha. `Desk::open` cobre a que está aberta; `Desk::closePanel` fecha todas.
- Abrir um tipo de janela que já está na pilha volta até ela, para o caminho não andar em círculos.
- Uma galeria que acabou de criar algo (forma, corpo 3D, fundo) se fecha: voltar e tocar em outro item criaria um segundo.
- Uma janela cujo clipe não é mais o selecionado é pulada. `Panel::onCovered` avisa a que foi coberta; a gravação de voz para aí.

## Alternativas

- Cada janela saber de onde veio: repetiria a mesma lógica em todas.
- *Animation* como aba dentro do texto: resolveria só esse caso.
