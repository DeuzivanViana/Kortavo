#pragma once

#include <list>

#include "platform/font_book.h"
#include "render/frame_painter.h"

namespace kortavo::platform {

// Titles and captions as pictures: lines, outline, shadow, box, and the word being said.
class TextArtist final : public render::TextPainter {
public:
    explicit TextArtist(const storage::UserFonts& fonts) : book_(&fonts) {}

    render::TextPicture paint(const render::TextSource& source, int canvasHeight) override;
    std::vector<render::TextPiece> pieces(const render::TextSource& source, int canvasHeight, bool letters) override;

private:
    struct Word {
        std::string text;
        int number;  // among all words
        float x = 0, width = 0;
        size_t firstCharacter = 0;
    };
    struct Line {
        std::vector<Word> words;
        float width = 0;
    };
    struct Painted {
        render::TextSource source;
        int canvasHeight;
        render::TextPicture picture;
    };

    // Where everything is in the picture.
    struct Page {
        FontBook::Face face;
        std::vector<Line> lines;
        float density = 1;  // pixels for a canvas height
        float size = 0, widest = 0, pad = 0, shadow = 0, glow = 0;
        float letters = 0, lineHeight = 0;  // of the font, and from line to line
        int outline = 0, width = 0, height = 0;

        float left(const Line& line, timeline::Align align) const;
        float top(size_t line) const { return pad + (lineHeight - letters) / 2 + lineHeight * static_cast<float>(line); }
    };

    std::vector<Line> layOut(const render::TextSource& source, const FontBook::Face& face, float maxWidth);
    Page pageOf(const render::TextSource& source, int canvasHeight);  // without lines when there is nothing to draw
    Page pageWith(const render::TextSource& source, int letterSize);   // in pixels, however large it gets
    Pixels draw(const render::TextSource& source, const Page& page);

    FontBook book_;
    std::list<Painted> recent_;  // the last used first
};

}  // namespace kortavo::platform
