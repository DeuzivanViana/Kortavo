# Modelos 3D com texturas e PBR

Pedido por Deuzivan em 2026-12-31: que o import de modelos 3D traga as texturas, o PBR e o resto do material.

## O que a pessoa vê

- *Open a 3D file* aceita GLB, glTF, OBJ, STL e ZIP. Pode escolher vários arquivos de uma vez: o modelo, o `.mtl`, o `.bin` e as imagens
  viram um só modelo.
- O modelo aparece com cor, relevo, rugosidade, metal, oclusão, brilho próprio, recortes e transparência.
- Se faltar um arquivo, o modelo entra assim mesmo e o app diz o nome do que faltou.
- *Shine* continua valendo: no meio, o material fica como o arquivo diz; acima e abaixo, mais polido ou mais fosco.

## Como é feito

- No projeto, um modelo é sempre um arquivo só, para não mudar salvar, exportar e limpar. O ZIP fica como veio; arquivos escolhidos juntos
  viram um `.tar`. `model/bundle.h` abre os três casos e acha um arquivo pelo nome, mesmo com a pasta ou as maiúsculas trocadas.
- `base/inflate.cpp` e `base/zip.cpp` são nossos: nenhuma biblioteca nova para o NativeForge e o Gradle.
- `model/gltf_file.cpp` lê o material inteiro e as extensões mais comuns (texture_transform, emissive_strength, unlit, transmission como
  transparência simples, specular-glossiness sem a textura de brilho). `model/materials.cpp` lê o MTL, com os campos de PBR; sem MTL,
  adivinha pelas palavras nos nomes das imagens, como `BaseColor` e `Normal`.
- `surfaceShader()` faz a luz (GGX) com um estúdio calculado como ambiente. Formas prontas e modelos sem material usam o shader de antes.
- No Android, o nome do arquivo escolhido vem do sistema (`SharedMedia.name`): o endereço muitas vezes só tem um número.

## Fora por enquanto

FBX e USDZ, animações e esqueletos do arquivo, compressão Draco e meshopt, texturas KTX2, imagem de ambiente (HDRI) escolhida pela pessoa,
sombras de um corpo no outro.
