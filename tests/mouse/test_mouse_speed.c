/* Offline test of src/mouse_speed.inc ([Interface] MouseSpeed, MouseSpeedFollowsScreen).
   Run: cc -O1 -o test_mouse_speed tests/mouse/test_mouse_speed.c -Isrc
   Prints MOUSE SPEED PASSED (exit 0) or the failures. */
#include <stdio.h>
static int g_cfgMouseSpeed = 100, g_cfgMouseFollow = 0, g_cfgCameraSpeed = 100;
#include "mouse_speed.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* n frames of d counts on x through ms_apply: the summed pixels */
static long run(int n, int d, int camera, int h) {
    long sum = 0; int i;
    for (i = 0; i < n; i++) { int st[4] = { d, 0, 0, 0 }; ms_apply(st, camera, h); sum += st[0]; }
    return sum;
}

int main(void) {
    int i, acc;
    /* factors */
    CHECK(ms_factor(100, 0, 2160) == 1000 && ms_factor(200, 0, 2160) == 2000 && ms_factor(50, 0, 480) == 500, "plain percent");
    CHECK(ms_factor(100, 1, 2160) == 2000 && ms_factor(100, 1, 1080) == 1000 && ms_factor(150, 1, 1440) == 2000, "follows the screen (x h/1080)");
    CHECK(ms_factor(5, 0, 1080) == 100 && ms_factor(5000, 0, 1080) == 8000, "clamped to 10-800 %%");
    CHECK(ms_factor(100, 1, 0) == 1000, "no screen height yet: plain percent");
    /* 100 %: exactly unchanged, nothing carried */
    g_cfgMouseSpeed = 100; g_cfgMouseFollow = 0;
    { int st[4] = { 7, -3, 0, 0 }; ms_apply(st, 0, 2160); CHECK(st[0] == 7 && st[1] == -3 && g_msAcc[0] == 0, "100 %% unchanged"); }
    /* no counts lost: 1000 frames of 1 count */
    for (i = 0; i < 6; i++) {
        static const int sp[6] = { 10, 50, 150, 200, 250, 800 };
        long want = 1000L * sp[i] / 100, got;
        g_cfgMouseSpeed = sp[i]; g_msAcc[0] = g_msAcc[1] = 0;
        got = run(1000, 1, 0, 2160);
        CHECK(got >= want - 1 && got <= want, "%d %%: 1000 x 1 count -> %ld px (want %ld)", sp[i], got, want);
        got = run(1000, -1, 0, 2160);
        CHECK(got <= -want + 1 && got >= -want, "%d %%: 1000 x -1 count -> %ld px", sp[i], got);
    }
    /* 50 %: 1, 1, 1, 1 -> 0, 1, 0, 1 */
    g_cfgMouseSpeed = 50; g_msAcc[0] = 0;
    { int out[4], k; for (k = 0; k < 4; k++) { int st[4] = { 1, 0, 0, 0 }; ms_apply(st, 0, 1080); out[k] = st[0]; }
      CHECK(out[0] == 0 && out[1] == 1 && out[2] == 0 && out[3] == 1, "50 %%: 0 1 0 1 (%d %d %d %d)", out[0], out[1], out[2], out[3]); }
    /* 150 %: no jumps of 2 for single counts in a row other than every second frame */
    g_cfgMouseSpeed = 150; g_msAcc[0] = 0;
    { int k, ok = 1; for (k = 0; k < 20; k++) { int st[4] = { 1, 0, 0, 0 }; ms_apply(st, 0, 1080); if (st[0] < 1 || st[0] > 2) ok = 0; } CHECK(ok, "150 %%: each count 1 or 2 px"); }
    /* sign symmetry */
    acc = 0; i = ms_scale(-37, 1333, &acc); { int a2 = 0, j = ms_scale(37, 1333, &a2); CHECK(i == -j && acc == -a2, "symmetric (%d %d, %d %d)", i, j, acc, a2); }
    /* reversal drops the carried fraction: at 50 % a move of +1 then -1 */
    acc = 0; ms_scale(1, 500, &acc); CHECK(acc == 500, "half a pixel carried");
    i = ms_scale(-1, 500, &acc); CHECK(i == 0 && acc == -500, "back: the old half dropped, a new half the other way (%d, %d)", i, acc);
    /* a factor change clears the fraction */
    g_cfgMouseSpeed = 50; g_msAcc[0] = 0; run(1, 1, 0, 1080);
    g_cfgMouseSpeed = 70; { int st[4] = { 0, 0, 0, 0 }; ms_apply(st, 0, 1080); CHECK(g_msAcc[0] == 0, "factor change clears"); }
    /* camera drag at CameraSpeed 100: the game's own speed whatever MouseSpeed is; the cursor's fraction cleared */
    g_cfgMouseSpeed = 300; g_msAcc[0] = 0; run(1, 1, 0, 1080);
    { int st[4] = { 5, -4, 0, 0 }; ms_apply(st, 1, 1080); CHECK(st[0] == 5 && st[1] == -4 && g_msAcc[0] == 0, "camera unchanged"); }
    /* CameraSpeed: its own factor and fraction, not following the screen, MouseSpeed not applied */
    g_cfgMouseSpeed = 100; g_cfgMouseFollow = 1; g_cfgCameraSpeed = 250;
    CHECK(ms_wanted(), "wanted with CameraSpeed");
    CHECK(run(1000, 1, 1, 2160) == 2500 && run(1000, -1, 1, 1080) == -2500, "camera 250 %%: 1000 single counts -> 2500, not x2 at 4K");
    g_cfgCameraSpeed = 50; CHECK(run(1000, 1, 1, 1080) == 500, "camera 50 %%: no count lost");
    { int st[4] = { 4, 6, 0, 0 }; g_msCAcc[0] = g_msCAcc[1] = 0; ms_apply(st, 1, 1080); CHECK(st[0] == 2 && st[1] == 3, "camera 50 %%: both axes"); }
    g_cfgMouseFollow = 0; g_cfgMouseSpeed = 200; g_cfgCameraSpeed = 100; g_msCAcc[0] = 0;
    CHECK(run(10, 3, 0, 1080) == 60 && run(10, 3, 1, 1080) == 30, "cursor 200 %%, camera 100 %%");
    g_cfgMouseSpeed = 100; CHECK(!ms_wanted(), "not wanted when all at 100");
    /* follows the screen: 4K doubles, 1080p unchanged */
    g_cfgMouseSpeed = 100; g_cfgMouseFollow = 1; g_msAcc[0] = 0;
    CHECK(run(10, 3, 0, 2160) == 60 && run(10, 3, 0, 1080) == 30, "follow: 4K x2, 1080p x1");
    CHECK(ms_wanted(), "wanted with follow");
    g_cfgMouseFollow = 0; CHECK(!ms_wanted(), "not wanted at 100 %% without follow");
    /* large movements, no overflow */
    g_cfgMouseSpeed = 800; g_msAcc[0] = 0; CHECK(run(1, 100000, 0, 1080) == 800000, "large movement");
    if (fails) { printf("MOUSE SPEED FAILED (%d)\n", fails); return 1; }
    printf("MOUSE SPEED PASSED\n");
    return 0;
}
