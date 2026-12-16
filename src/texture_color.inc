/* texture_color.inc - [Textures] FullColor (experimental, default off): textures in all their colors.
 *
 * The game sets flag 0x40 in every CreateTexture description, and the renderer then makes the copy it draws
 * from in DXT1 whatever the texture's own format: at most 4 colors per 4x4 texels and on/off transparency
 * (RENDERER_API "DXT1 slots"; DEVLOG 2026-12-16). FullColor=1 hands the renderer a copy of the description
 * without the flag. It runs before every other CreateTexture hook, so the font pages, the HD slots and our own
 * slots (their descriptions are copies of the font page's) follow. Read at the game's texture creation: next start.
 * An HD slot with Compress=1 has a DXT1 surface of its own, so it stays compressed.
 */
#define FC_COMPRESS 0x40u             /* description +0x14 (record +0x28): "compress the copy" */

/* plain C (tests/textures/test_texture_log.c): description d without the flag, into out (16 dwords); 1 if it was set */
static int fc_clear(const unsigned* d, unsigned* out) {
    int i;
    for (i = 0; i < 16; i++) out[i] = d[i];
    out[5] &= ~FC_COMPRESS;
    return (d[5] & FC_COMPRESS) != 0;
}

#ifndef TL_TEST
static void fc_hook(int idx, DWORD* frame) {
    static unsigned desc[16];         /* the renderer copies it before it returns */
    static int n;
    if (!g_cfgFullColor) return;
    if (idx == IDX_BeginTextureCreation) n = 0;
    if (idx == IDX_CreateTexture && readable((const void*)frame[3], 0x40) && fc_clear((const unsigned*)frame[3], desc)) { frame[3] = (DWORD)desc; n++; }
    if (idx == IDX_EndTextureCreation) LOG("full color: %d of the game's textures without the renderer's compression (experimental, [Textures] FullColor)\r\n", n);
}
#endif
