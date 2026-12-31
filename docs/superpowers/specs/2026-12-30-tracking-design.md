# Rastreamento: prender uma camada a algo do vídeo

Pedido por Deuzivan em 2026-12-30: ligar a posição de um texto, por exemplo, a um objeto em movimento no vídeo, como um rosto, de forma
modular. Antes só havia o estabilizador, que mede a câmera inteira, e keyframes à mão.

## O que a pessoa vê

- *Track*, no vídeo: uma caixa sobre a imagem, que se põe em um rosto, uma mão ou um objeto. *Track it* segue o que está nela para a
  frente e para trás. Cada alvo tem nome e pode ser apagado. Onde ele escapar: parar ali, repor a caixa e *Correct from here*.
- *Pin to*, em texto, legenda, forma, imagem, corpo 3D ou grupo: escolher um alvo, ou rastrear um novo dali mesmo. *Position*, *Size*,
  *Rotation* e *Hide while it is out of sight* ligam e desligam um a um; *Smooth* suaviza. *Put on it* centra a camada no alvo e
  *To keyframes* troca o vínculo por keyframes. Em legendas, *To all* prende todas.
- Ao prender ou soltar, nada pula. A camada presa ainda pode ser movida e animada.

## Como é feito

Alvo, vínculo e cálculo são três peças separadas; ver *Pins* em docs/ARCHITECTURE.md.

## Alternativas

- Gravar keyframes direto: simples, mas mover, cortar ou mudar a velocidade do vídeo desfaria o vínculo. Ficou como opção.
- Detector de rostos com rede neural: só acharia rostos e pediria um modelo no app. A caixa segue qualquer coisa.

## Fora por enquanto

- Um vínculo não alcança um vídeo fora do grupo da camada; pode-se prender o grupo inteiro.
- Com câmera 3D, a caixa é desenhada como se não houvesse câmera, e a camada precisa estar na mesma profundidade do vídeo.
