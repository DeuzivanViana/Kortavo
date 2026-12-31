# Curvas de cor, ajuste por cor e LUTs

Pedido por Deuzivan em 2026-12-31 ("Adicione todos", da lista de recursos): curvas de cor, ajuste por cor (HSL) e LUTs `.cube`.

## O que a pessoa vê

*Adjust* passa a ter quatro abas, em qualquer camada com imagem e nos efeitos sobre tudo:

- **Basic**: os 11 ajustes de antes, iguais.
- **Curves**: uma curva para todas as cores e uma para vermelho, verde e azul. Tocar põe um ponto, arrastar move, a lixeira tira.
- **Colors**: oito cores (vermelho, laranja, amarelo, verde, água, azul, roxo, magenta), cada uma com matiz, saturação e luz.
- **LUT**: abre um `.cube`, mostra os que já estão no projeto e a força do escolhido.

*To all* e *Copy look* levam as quatro abas juntas. Os números de *Colors* e a força do LUT aceitam keyframes; as curvas não.

## Como é feito

- `timeline/grading.h` guarda tudo em `Look::grading`. O LUT é um arquivo do projeto (`AssetKind::Lut`), então salvar, levar o projeto e
  limpar arquivos sem uso já funcionam.
- `media/lut.h` lê `.cube` de 1D e 3D, com o domínio e a faixa do Resolve, até 129 por lado. Um arquivo só com curvas vira um cubo.
- O preview lê o LUT em outra thread e o desenha quando chega; a exportação espera por ele (`engine/file_shelf.h`, a mesma prateleira
  dos modelos 3D).
- `layerShader()` faz tudo na mesma passada: uma tabela de 256x2 para curvas e matizes e uma textura 3D para o LUT.
- Ordem: LUT, Basic, curvas, cores, filtro. O LUT vem primeiro porque espera as cores como foram filmadas (log), e o resto age sobre o
  que se vê.

## Fora por enquanto

LUTs guardados para todos os projetos, histograma atrás da curva, keyframes na curva, conta-gotas para achar a cor, arquivos com 1D e 3D juntos
e outros formatos (`.3dl`, `.look`).
