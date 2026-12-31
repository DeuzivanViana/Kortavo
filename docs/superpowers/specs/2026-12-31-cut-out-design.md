# Remover o fundo sem tela verde

Aprovado por Deuzivan em 2026-12-31, na lista de doze recursos: recortar a pessoa com um modelo no próprio celular.

## O que a pessoa vê

- Botão **Cut out** ao lado de *Green screen*, para vídeos e fotos, em qualquer trilha.
- *Cut the people out* examina o trecho do clipe uma vez, com progresso e cancelamento, e o fundo some na prévia e na exportação.
  *With finer edges, slower* usa imagens maiores.
- Depois: manter a pessoa ou o fundo, *Shrink* e *Feather* (com keyframes), ver a máscara e examinar de novo com bordas mais finas.
- Se o clipe for esticado além do que foi examinado, o painel avisa e oferece examinar o que falta.

## Modelos comparados

| Modelo | Licença | Tamanho | Resultado em vídeos reais |
| --- | --- | --- | --- |
| **Robust Video Matting, MobileNetV3** (escolhido) | GPL-3.0, a mesma do Kortavo | 3,9 MB em 8 bits | corpo inteiro e várias pessoas, bordas firmes, memória entre quadros |
| MediaPipe Selfie Segmentation | Apache 2.0 | 0,25 MB | bom de perto; deixa restos do fundo no corpo inteiro e em cenas cheias |

## Como é feito

- Sem biblioteca nova: uma runtime pronta (ONNX Runtime, TensorFlow Lite, ncnn) precisaria existir também no NativeForge e aumentaria o APK.
  `src/vision` faz as contas em C++ comum, com o mesmo resultado do modelo original.
- O exame é feito uma vez e guardado num arquivo `.matte` na pasta do projeto, em vez de rodar durante a prévia: a prévia fica leve,
  a exportação sai igual a ela e o modelo pode lembrar os quadros anteriores.
- O modelo vai dentro do programa, então funciona sem rede desde o primeiro uso.

## Limites

- Recorta pessoas, não objetos nem animais. O que a pessoa segura pode sumir.
- Um clipe invertido depois do recorte precisa ser examinado outra vez.
