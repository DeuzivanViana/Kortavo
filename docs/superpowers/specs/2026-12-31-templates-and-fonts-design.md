# Templates and fonts of the user

Asked for: save an edit as a template and begin others with it, with other videos, photos and texts; import TTF and OTF fonts.
Approved as a part of the list of twelve features; the choices below are Claude's.

## Fonts

- Kept for all projects by `storage::UserFonts`, in `fonts/` beside the preferences. The id is `user-` and the beginning of the
  SHA-256 of the file: the same font has the same id on every phone, and twice the same is one.
- `base/font_file.h` looks at the tables and reads the name. What is no font, or one for web pages, is refused with a sentence. A ZIP,
  as Google Fonts and DaFont give it, brings all fonts in it.
- Text > Font has "All" (the user's first) and "Imported", and a button to import. One that was deleted is drawn as the standard font.
- A packed project takes its fonts along (`fonts/<id>`), and opening it adds them. Older versions pass over them.

The alternative was fonts as assets of a project. Then each project would need its own import.

## Templates

- A template is a project in a second `storage::ProjectStore`, `templates/`. So there is no new format, and all that a project can have
  a template can. "Save template" is in the utilities and in the menu of a project.
- The round button of the list of projects, "From a template": a copy becomes a project and opens with the panel "Swap media".
- That panel shows the places for videos and photos, and the texts. It works in any project, changes the open one, and can be undone.
  `edit/places.h` finds the places:
  - Clips that show the same stretch of the same file, or go on where another ends, are one place. So are all clips of one photo, and
    texts that say the same.
  - What is locked stays: that is how the maker of a template keeps a logo.
- The movie keeps its rhythm: a clip never changes its length. A video that is too short for its place is slowed down, down to a tenth
  of the speed; below that it is refused.
- Captions are not listed, as they belong to what was said. The panel offers to remove them.

The alternative was a screen of its own that asks for everything first. It could not show the result, and would need a second gallery.
