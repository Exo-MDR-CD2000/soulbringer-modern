Soulbringer Modern - widescreen menu art
========================================

These files are the extra parts of the 16:9 menus ([Interface] WideMenus=1 in
SoulbringerModern.ini). The game's own menu picture stays in the middle; the
mod draws these beside it and over it. So far: the main menu
and the options screen.

  fe_wide_top.b16     the two side strips, upper half (columns 0-127 = left
                      strip, 128-255 = right strip)
  fe_wide_bottom.b16  the two side strips, lower half
  fe_wide_rod.b16     two small patches (top left corner, 32 x 45 each) over
                      the old ends of the handle bar
  opt_wide_top.b16    the options screen's side strips, upper half
  opt_wide_bottom.b16 the options screen's side strips, lower half

Each file is a 256 x 256 page of 16-bit A1R5G5B5 pixels, the game's own
texture format (.b16). The art was made by the Soulbringer Modern author from
the game's original menu textures (data\fe*.b16, data\opt*.b16). The game's own files are not
changed.

The art may be edited: Soulbringer Modern loads whatever these files hold. If
a file is missing or is not exactly one page (131072 bytes), that
screen stays 4:3 with black bars.
