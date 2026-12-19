Soulbringer Modern - widescreen menu art
========================================

These files are the extra parts of the 16:9 menus ([Interface] WideMenus=1 in
SoulbringerModern.ini). The game's own menu picture stays in the middle; the
mod draws these beside it and over it. So far: the main menu,
the options screen, the load/save list, the loading screen, the inventory,
the character screen, the item description, the trade screen and the quest
journal.

  fe_wide_top.b16     the two side strips, upper half (columns 0-127 = left
                      strip, 128-255 = right strip)
  fe_wide_bottom.b16  the two side strips, lower half
  fe_wide_rod.b16     two small patches (top left corner, 32 x 45 each) over
                      the old ends of the handle bar
  opt_wide_top.b16    the options screen's side strips, upper half
  opt_wide_bottom.b16 the options screen's side strips, lower half
  ls_wide_top.b16     the load/save list's side strips, upper half: its gold
                      frame, moved out to the screen's edges
  ls_wide_bottom.b16  the load/save list's side strips, lower half
  ls_patch_top.b16    over the old frame's sides in the game's picture, upper
                      half (columns 0-89 = left, 90-179 = right)
  ls_patch_bottom.b16 the same, lower half
  load_wide_top.b16   the loading screen's side strips, upper half
  load_wide_bottom.b16  the loading screen's side strips, lower half
  load_wide_edge.b16  four thin patches (top left corner) over a bright line
                      down both edges of the game's picture
  inv_wide_top.b16    the inventory's side strips, upper half
  inv_wide_bottom.b16 the inventory's side strips, lower half
  inv_wide_bar.b16    the inventory's long bottom bar between the strips, and
                      four small patches above it (the bar's gauge fills come
                      from ..\hud\tpage77_wide.b16)
  char_wide_top.b16   the character screen's side strips, upper half
  char_wide_bottom.b16  the character screen's side strips, lower half
  char_wide_bar.b16   the character screen's long bottom bar between the
                      strips, and two small patches above it
  item_wide_top.b16   the item description's side strips, upper half
  item_wide_bottom.b16  the item description's side strips, lower half
  item_wide_bar.b16   the item description's long bottom bar between the
                      strips, and a small patch above it
  item_wide_rings.b16 three patches over the rings at the lower right of the
                      game's picture, which are lighter than the left ones
                      (rows 0-71 are not used)
  trade_wide_top.b16  the trade screen's side strips, upper half
  trade_wide_bottom.b16 the trade screen's side strips, lower half
  trade_wide_bar.b16  the trade screen's long bottom bar between the strips,
                      and two small patches above it
  trade_wide_bands.b16 two parts of its background without hard edges
                      (rows 0-71 are not used)
  qst_wide_top.b16    the quest journal's new parts, upper half: beside the
                      book's spine (columns 0-45), the page frame's left
                      stretch (46-127), its right stretch (128-209) and beside
                      the page edges (210-255); the game's own picture is
                      drawn in pieces around them
  qst_wide_bottom.b16 the same, lower half (rows 0-175), then the first
                      quarter of its long bottom bar (rows 176-255)
  qst_wide_bar.b16    the rest of the bottom bar, in three pieces of 256
                      columns (rows 0-79, 80-159, 160-239)
  mac_wide_top.b16    the spell book's new parts, upper half: the orb band's
                      two gold-drum ends (rows 0-99; left columns 0-127,
                      right 128-255), then the red art on the left (rows
                      100-255); the game's own picture is drawn in pieces
                      around them, its middle and side panel moved right
  mac_wide_bottom.b16 the red art on the left, lower half (rows 0-175), then
                      the first quarter of its long bottom bar (rows 176-255)
  mac_wide_bar.b16    the rest of the bottom bar, in three pieces of 256
                      columns (rows 0-79, 80-159, 160-239)

Each file is a 256 x 256 page of 16-bit A1R5G5B5 pixels, the game's own
texture format (.b16). The art was made by the Soulbringer Modern author from
the game's original menu textures (data\fe*.b16, data\opt*.b16, data\ls*.b16,
data\load*.b16, data\inv*.b16, data\nco*.b16, data\exa*.b16, data\trd*.b16, data\qst*.b16 and data\mac*.b16). The game's own files are not
changed.

The art may be edited: Soulbringer Modern loads whatever these files hold. If
a file is missing or is not exactly one page (131072 bytes), that
screen stays 4:3 with black bars.
