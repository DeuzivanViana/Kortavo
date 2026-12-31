# Smaller controls

Asked for: sliders and buttons in the panels felt fat. Smaller by default, adjustable in the settings; buttons that follow one
rule; the mute button shows whether it is on; a gear and an export icon in the bar; icons in place of words where they are clear.

## Approach

`Painter` has a `Density`: the scale of all layout units, the knob of a slider and the font of the body text. The editor sets it
around a panel, the settings and the export sheet around themselves (`ui/density.h` maps the preference). So no panel knows
about it. The alternatives were to change the numbers in every panel, which could not be adjusted, or to scale the whole
program, which would also shrink the timeline and the bar of tools.

- Settings, Editing, "Size of sliders and buttons": Compact (86 %, the default), Medium (93 %), Large (as before).
- Only the look gets smaller where it can: a slider is still touched along its whole row. How far a finger has to go on a pad
  is the same in every size.
- What is seen of a button is never higher than `size::face`, of a chip `size::chip`, whatever row it is given.
- A button with only an icon tells its name when a finger is held on it.
- A panel with several pages leads back from its title, like panels opened from another (`Panel::pageBefore`).
- "Mute videos" is lit, has another icon and says "Videos muted" when every video of the main track that has sound is muted.
  The Volume tool of a muted clip has the same icon.
- The format is the first of the utilities, not in the bar; the export icon has nothing behind it (`ButtonStyle::Bare`).
- The settings do not explain what their names already say.
