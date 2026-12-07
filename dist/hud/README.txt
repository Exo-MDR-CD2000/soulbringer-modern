Soulbringer Modern - extended HUD art
=====================================

These files are the bottom bar of the extended HUD ([Interface] Hud=extended
in SoulbringerModern.ini): a native 16:9 HUD whose bar runs across the whole
screen, with the compass and inventory at the far left, longer gauges and the
centre button in the middle.

  tpage_wide_A.b16   the bar's first three quarters (page rows 176, 80, 0)
  tpage_wide_B.b16   the bar's last quarter (page row 0)
  tpage77_wide.b16   the longer health and mana gauge fills (265 texels)

Each file is a 256 x 256 page of 16-bit A1R5G5B5 pixels, the game's own
texture format (.b16). The art was made by the Soulbringer Modern author by
rearranging and repeating pixels of the game's original HUD textures
(data\tpage74.b16, data\tpage77.b16); no pixel was drawn from anywhere else.
It is shipped with the mod so it can be retouched; the game's own files are
not changed.

The art may be edited: Soulbringer Modern loads whatever these files hold
(the log says "retouched art"). If a file is missing or is not exactly one
page (131072 bytes), the mod rebuilds the bar from the game's own textures
instead; if that is not possible either, Hud=extended behaves as Hud=right.
