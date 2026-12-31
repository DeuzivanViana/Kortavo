# Limpeza de voz e música que abaixa com a fala

Pedido por Deuzivan em 2026-12-31 ("Adicione todos", sobre uma lista de recursos).

## O que a pessoa vê

- **Clean voice**, em qualquer clipe com som: *Off*, *Voice*, *Noisy place* e *Radio* em um toque, e os controles *Less noise*, *Bass*,
  *Middle*, *Treble* e *Compressor*. *To all* leva o ajuste para os outros clipes da camada.
- **Volume > Under voices**: quanto o clipe abaixa enquanto há fala nos outros. Vale também para grupos. 0% é desligado.

## Decisões

- Tudo acontece ao tocar e ao exportar; o arquivo não muda e nada precisa ser processado antes.
- Quem abaixa ouve todos os clipes que não abaixam. A fala é reconhecida pelo volume nas frequências da voz, que vai e volta; um ruído
  constante não conta depois de alguns segundos. Não é reconhecimento de palavras: outra música sem *Under voices* também conta.
- O ruído é o que cada frequência nunca deixa de ter em cerca de 1,6 s. Serve para ventilador, ar, chiado; não para cachorro ou buzina.
  Música com notas longas perde parte delas.
- Alternativas deixadas de lado: criar um arquivo limpo (espera e espaço) e uma rede neural (peso no APK e no processador do celular).

## Falta conferir no celular

Voz real, o custo com vários clipes limpos ao mesmo tempo, e a rapidez ao pular na linha do tempo.
