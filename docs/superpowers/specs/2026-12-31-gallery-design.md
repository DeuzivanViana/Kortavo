# As mídias do celular dentro do app

Pedido por Deuzivan em 2026-12-31: mostrar as fotos e os vídeos do celular no próprio app, com a janela de adicionar mídia
redesenhada para isso e ainda com a criação de fundos.

## O que a pessoa vê

- *Add media* e *Overlay* abrem uma janela com duas abas: **Phone** e **Backgrounds**. A segunda é a galeria de fundos, inteira.
- **Phone** mostra uma grade, do mais novo ao mais antigo, com a duração dos vídeos. Filtros: *Recent*, *Videos*, *Photos* e cada álbum.
- Tocar escolhe, e o número diz a ordem em que entram. *Add 3* põe todos no filme.
- O ícone ao lado dos filtros abre o seletor do sistema, para o que está em outro app, na nuvem ou no cartão.
- *Replace* usa a mesma grade, sem fundos; um toque já troca.
- A permissão só é pedida ali, com um botão. No Android 14 a pessoa pode liberar só algumas; a janela diz isso e oferece *Allow more*.
  Se o Android não perguntar mais, o botão abre as configurações do app.

## Como é feito

- `studio::Gallery` é a interface; `platform/android_gallery.cpp` fala com `PhoneGallery.kt` (MediaStore), e o computador lê as pastas de
  imagens e vídeos. Sem a classe em Kotlin, como quando o NativeForge roda o programa, sobra o seletor do sistema.
- `studio::GalleryShelf` traz a lista e as miniaturas em duas threads. Só as linhas visíveis são pedidas, e ficam no máximo 160 na memória.
- `ui/media_panel.cpp` é a janela. A aba de fundos é o painel que já existia, desenhado dentro dela.
- HEIC, HEIF e AVIF são convertidos para JPEG ao importar (Android 9 em diante): o programa não lê esses formatos.
- Os arquivos continuam sendo copiados para o projeto, então apagar o original não estraga o filme.

## Fora por enquanto

Prévia grande antes de adicionar, busca por nome e músicas do celular na mesma janela.
