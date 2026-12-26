/* test_kinds.c -- when "Bluetooth Audio" is offered. */
#include <stdio.h>
#include <string.h>
#include "../src/bt_kinds.c"

static int bad, asked, nKeys;
static unsigned char keys[8][6];
static void ok(int c, const char *what) { if (!c) { printf("  FAIL %s\n", what); bad++; } }
void BT_DeferRequest(void) { asked++; }
int BT_LinkKeyGetByIndex(int i, unsigned char *a, unsigned char *k, unsigned char *t)
{ (void)k; if (i >= nKeys) return 0; memcpy(a, keys[i], 6); *t = 0; return 1; }

int main(void)
{
    unsigned char mouse[6] = { 1, 2, 3, 4, 5, 6 }, phones[6] = { 9, 8, 7, 6, 5, 4 }, x[6] = { 0 };
    int i;
    ok(!BT_AudioPaired(), "nothing paired");
    BT_KindNote(phones, 0x240404); ok(!BT_AudioPaired(), "seen, not paired");
    memcpy(keys[nKeys++], mouse, 6); ok(BT_AudioPaired(), "unknown counts");
    BT_KindNote(mouse, 0); ok(BT_AudioPaired(), "class 0 says nothing");
    BT_KindNote(mouse, 0x2580); ok(!BT_AudioPaired(), "a mouse");
    asked = gKindsDirty = 0; BT_KindNote(mouse, 0x2580); ok(!asked && !gKindsDirty, "no news, no write");
    BT_KindGuess(mouse, BT_KIND_AUDIO); ok(!BT_AudioPaired(), "a guess never wins");
    memcpy(keys[nKeys++], phones, 6); ok(BT_AudioPaired(), "headphones too");
    nKeys = 1; ok(!BT_AudioPaired(), "unpaired");
    for (i = 0; i < 40; i++) { x[5] = (unsigned char)i; BT_KindGuess(x, BT_KIND_HID); }
    ok(gKindCount == BT_KINDS_MAX && BT_AudioPaired(), "forgotten is unknown");
    printf(bad ? "%d checks FAILED\n" : "all kinds tests passed\n", bad);
    return bad != 0;
}
