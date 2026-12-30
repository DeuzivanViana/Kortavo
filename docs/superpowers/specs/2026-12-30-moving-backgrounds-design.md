# Fundos de vídeo em movimento

Pedido por Deuzivan em 2026-12-30: criar fundos dentro do app, como grades com linhas que se distorcem suavemente, com muitas
possibilidades artísticas, a partir de uma escolha entre importar e criar ao adicionar mídia. Ele deixou os detalhes comigo
("faça do melhor jeito"); o que segue são as minhas decisões, para ele corrigir.

## O que a pessoa vê

- **Add media** e **Overlay** perguntam primeiro: *Import* (vídeos e fotos) ou *Create* (fundos em movimento).
- *Create* abre a galeria: 40 fundos prontos, os 35 padrões em quatro grupos (Lines, Shapes, Colors, Light) e *Surprise*, que sorteia
  uma combinação. As miniaturas se movem.
- O fundo entra no cursor com 5 segundos, começa a tocar e abre o painel *Background*, que repete só esse clipe enquanto está aberto.
- Abas: *Settings* (até três ajustes próprios do padrão, linha, brilho, movimento, zoom, ângulo), *Distortion* (12 formas de distorcer,
  força e tamanho), *Colors* (24 paletas e três cores), *Pattern* e *Ready*. O dado sorteia outro.

## Abordagens

1. **Fórmulas na placa gráfica, padrão e distorção separados (escolhida).** Nítido em qualquer resolução, sem arquivo, sem limite de
   duração, e cada padrão combina com cada distorção. Já existia uma base: os antigos *Backdrops*, com oito padrões e duas cores.
2. **Vídeos prontos dentro do app.** Simples, mas pesa no APK e não dá para ajustar.
3. **Gerar um arquivo de vídeo e importar.** Funciona com o resto do app sem mudanças, mas congela os ajustes e ocupa espaço.

## Como é feito

- `timeline::BackdropContent` ganhou terceira cor, ajustes, linha, brilho, zoom, ângulo, distorção, velocidade e o instante em que começa.
  Projetos antigos abrem iguais: o que falta no arquivo fica neutro. Um fundo cortado continua de onde parou.
- Um padrão é uma entrada em `render/patterns.cpp`; uma distorção, em `render/warps.cpp`; paletas e prontos, em
  `render/backdrop_presets.cpp`. `gl/pattern_shader.cpp` junta padrão e distorção em um programa.
- As linhas são medidas na tela depois da distorção, então têm a mesma espessura em todo lugar, na prévia e no vídeo exportado.
- Quase todo número aceita keyframes. A velocidade não: mudá-la no meio faria o movimento saltar.

## Fora por enquanto

Fundo que reage à música, laço perfeito (fim igual ao começo) e cores livres além das 20 do app.
