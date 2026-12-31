# Transform por toque

Pedido por Deuzivan em 2026-12-30: os controles de *Transform* ("Across", "Down") eram específicos demais e pouco práticos. A referência é o
*Move & Transform* do Alight Motion, pelo conceito e não pela aparência: arrastar move o objeto a partir do centro dele, com snaps e as
funções de quem edita a sério.

## O que a pessoa vê

- Um painel só, sem a escolha entre sliders e área de toque. Em cima, o que o dedo faz: *Move*, *Scale*, *Rotate*, *Tilt*, *Skew* e *Look*.
- A área grande mostra o quadro visto de longe, com o contorno real da camada, também quando ela saiu do quadro. O dedo move a camada a
  partir de onde ela está, na mesma distância que anda, e nunca cobre a imagem. Dois dedos movem, giram e dimensionam em qualquer aba com o
  quadro.
- Os valores (*Position X*, *Position Y*, *Depth*...) aceitam um toque para digitar, um arrasto para o lado para ajustar, e têm o losango.
- À esquerda da área: *Snap* liga os encaixes, *Fine* faz tudo andar um quinto, *Free / Only X / Only Y* prende um eixo, e *Linked* separa
  largura e altura.
- Encaixes ao mover: o meio e as bordas da camada no meio e nas bordas do quadro e das outras camadas (e nos terços, quando estão à mostra),
  com linha e vibração. Ao dimensionar: 100% e o tamanho do quadro. Ao girar: de 45 em 45 graus. O dedo direto na imagem usa os mesmos.
- Embaixo, ações da aba (*Center X*, *Fit*, *Fill*, *+90°*, *Mirror*...), *Reset* só do que a aba muda, e a linha de keyframes com *Flow*.

## Como é feito

- `Transform` ganha `stretchX`, `stretchY`, `slantX` e `slantY`, animáveis como os outros. `timeline/slant.h` diz o que a distorção faz com um
  ponto; o shader, o contorno, o toque, os pontos de uma forma e o desfazer de grupos seguem a mesma conta. Projetos antigos abrem iguais.
- `edit/layer_snapping` escolhe a linha mais próxima em um eixo. `ui/layer_drag` move a camada, na imagem e no painel.
- Um corpo 3D não estica nem distorce: *Scale* usa a largura e a altura dele, e *Skew* não aparece.

## Alternativas

- Manter os sliders como segunda opção: dois painéis para a mesma coisa, e o pior deles era o que abria primeiro.
- Copiar a disposição do Alight Motion, com ícones dos dois lados: a pessoa pediu para não ser igual, e nomes dizem mais que ícones.
- Ponto de giro fora do centro: fica para depois; a pessoa pediu a partir do centro.
