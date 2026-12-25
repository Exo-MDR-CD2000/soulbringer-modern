/* launcher_saves.inc - plain C, no Windows calls: the game's save list (data\save\save.dat) for the
   launcher's Saves tab (sbm_launcher.c) and its offline test (tests/launcher/test_launcher_core.c).
   2026-12-25, the user's request: the game can only overwrite or load a save, never delete one.

   save.dat, read from SoulbringeVCnoeax.exe (DEVLOG 2026-12-25 "the save list"): always 5 records of 0x88
   bytes (680 bytes; the game reads and writes the whole table at 0x1E48920, loops at 0x635A00/0x635AD0,
   0x44B480). One record:
     +0x00 int16  slot: the folder data\save\save<slot> holding s_ai.sav, s_main.sav, s_script.sav;
                  -1 = an empty row
     +0x02 WCHAR  name[64] (UTF-16, zero-ended)
     +0x82 int16  1 in every used record seen
     +0x84 uint32 the save's time (Unix seconds; equal to the slot files' write time)
   With no save.dat the game writes 5 empty records itself (0x635B44): slot -1, name zeroed, time 0; +0x82
   is zero there too (static memory). That is what ls_clear writes: a deleted save leaves the row as a new
   game's empty one. The autosave (save-1) is not in save.dat. The slot folders are never removed: the game
   cannot make one again (KNOWN_CRASHES "how to record"). */

#define LS_N    5
#define LS_REC  0x88
#define LS_SIZE (LS_N * LS_REC)
#define LS_NAME 64

typedef struct {
    int      slot;                      /* -1 = empty */
    unsigned short name[LS_NAME + 1];   /* UTF-16, zero-ended */
    int      used;                      /* +0x82 */
    unsigned time;                      /* Unix seconds */
} LsSave;

static unsigned ls_u16(const unsigned char *p) { return (unsigned)p[0] | (unsigned)p[1] << 8; }
static unsigned ls_u32(const unsigned char *p) { return ls_u16(p) | ls_u16(p + 2) << 16; }

/* the table as read: 0 when it is not the game's 680 bytes */
static int ls_parse(const unsigned char *b, int n, LsSave out[LS_N]) {
    int i, j;
    if (!b || n != LS_SIZE) return 0;
    for (i = 0; i < LS_N; i++) {
        const unsigned char *r = b + i * LS_REC;
        LsSave *s = &out[i];
        unsigned v = ls_u16(r);
        s->slot = v >= 0x8000 ? (int)v - 0x10000 : (int)v;
        for (j = 0; j < LS_NAME; j++) { s->name[j] = (unsigned short)ls_u16(r + 2 + 2 * j); if (!s->name[j]) break; }
        for (; j <= LS_NAME; j++) s->name[j] = 0;
        s->used = (int)ls_u16(r + 0x82);
        s->time = ls_u32(r + 0x84);
    }
    return 1;
}

/* a row with a save in it (the list shows only these; slot folders save0 ... save99) */
static int ls_has(const LsSave *s) { return s->slot >= 0 && s->slot < 100; }

/* record i made the game's own empty record (slot -1, the rest zero) */
static void ls_clear(unsigned char *b, int i) {
    unsigned char *r = b + i * LS_REC;
    int k;
    for (k = 0; k < LS_REC; k++) r[k] = 0;
    r[0] = 0xFF; r[1] = 0xFF;
}

/* the same save still in row i (the file may have changed since the list was shown) */
static int ls_same(const LsSave *a, const LsSave *b) {
    int j;
    if (a->slot != b->slot || a->time != b->time) return 0;
    for (j = 0; j <= LS_NAME; j++) if (a->name[j] != b->name[j]) return 0;
    return 1;
}

/* Unix seconds (plus a bias in seconds: the time zone) -> "2026-12-24 17:16" (or with seconds, sep ':'
   or '.': folder names cannot hold ':'); days from the civil-from-days method (H. Hinnant), 32-bit only */
static void ls_date(unsigned t, int bias, int secs, char sep, char *o) {
    unsigned s = (bias < 0 && t < (unsigned)-bias) ? 0 : t + (unsigned)bias;   /* no 64-bit maths: no C runtime */
    int days, rem, y, m, d, era, doe, yoe, doy, mp, k = 0;
    days = (int)(s / 86400u); rem = (int)(s % 86400u);
    days += 719468;
    era = days / 146097;
    doe = days - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2) y++;
#define LS_2(v) (o[k++] = (char)('0' + (v) / 10 % 10), o[k++] = (char)('0' + (v) % 10))
    o[k++] = (char)('0' + y / 1000 % 10); o[k++] = (char)('0' + y / 100 % 10); LS_2(y);
    o[k++] = '-'; LS_2(m); o[k++] = '-'; LS_2(d);
    o[k++] = ' '; LS_2(rem / 3600); o[k++] = sep; LS_2(rem / 60 % 60);
    if (secs) { o[k++] = sep; LS_2(rem % 60); }
#undef LS_2
    o[k] = 0;
}

/* the deleted save's folder name under SoulbringerModern\deleted_saves\:
   "<date and time with '.'> slot<N> <name>", the name kept to letters, digits, space, '-', '_' (others
   '_'), at most 40 characters, no trailing space or dot */
static void ls_folder_name(const LsSave *s, int bias, char *o, int cap) {
    char d[24];
    int k = 0, j, kept = 0;
    ls_date(s->time, bias, 1, '.', d);
    for (j = 0; d[j] && k < cap - 1; j++) o[k++] = d[j];
    if (k < cap - 12) {
        o[k++] = ' '; o[k++] = 's'; o[k++] = 'l'; o[k++] = 'o'; o[k++] = 't';
        if (s->slot >= 10) o[k++] = (char)('0' + s->slot / 10 % 10);
        o[k++] = (char)('0' + (s->slot < 0 ? 0 : s->slot % 10));
    }
    if (s->name[0] && k < cap - 2) o[k++] = ' ';
    for (j = 0; s->name[j] && kept < 40 && k < cap - 1; j++, kept++) {
        unsigned c = s->name[j];
        int ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_';
        o[k++] = ok ? (char)c : '_';
    }
    while (k > 0 && (o[k - 1] == ' ' || o[k - 1] == '.')) k--;
    o[k] = 0;
}
