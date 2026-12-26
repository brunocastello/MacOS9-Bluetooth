/* bt_kinds.c -- see bt_kinds.h. */
#include "bt_avshare.h"
#include "bt_defer.h"
#include "bt_kinds.h"
#include "bt_linkkey_db.h"

BTKind       gKinds[BT_KINDS_MAX];
int          gKindCount;
volatile int gKindsDirty;

static int Find(const unsigned char *a, unsigned long *hi, unsigned long *lo)
{
    int i;
    *hi = ((unsigned long)a[0] << 16) | ((unsigned long)a[1] << 8) | a[2];
    *lo = ((unsigned long)a[3] << 16) | ((unsigned long)a[4] << 8) | a[5];
    for (i = 0; i < gKindCount; i++) if (gKinds[i].hi == *hi && gKinds[i].lo == *lo) return i;
    return -1;
}

void BT_KindNote(const unsigned char *a, unsigned long cod)
{
    unsigned long hi, lo;
    int i = Find(a, &hi, &lo), k;
    if (cod == 0 || (i >= 0 && gKinds[i].cod == cod)) return;
    if (i < 0) {
        if (gKindCount == BT_KINDS_MAX) {               /* full: the oldest goes */
            for (k = 1; k < BT_KINDS_MAX; k++) gKinds[k - 1] = gKinds[k];
            gKindCount--;
        }
        i = gKindCount;
        gKinds[i].hi = hi;
        gKinds[i].lo = lo;
        gKinds[i].cod = cod;
        gKindCount++;
    } else gKinds[i].cod = cod;
    gKindsDirty = 1;
    BT_DeferRequest();
}

void BT_KindGuess(const unsigned char *a, unsigned long cod)
{
    unsigned long hi, lo;
    if (Find(a, &hi, &lo) < 0) BT_KindNote(a, cod);
}

int BT_AudioPaired(void)
{
    unsigned char a[6], key[16], type;
    unsigned long hi, lo;
    int i, k;
    for (i = 0; BT_LinkKeyGetByIndex(i, a, key, &type); i++) {
        k = Find(a, &hi, &lo);
        if (k < 0 || BT_CodIsAudio(gKinds[k].cod)) return 1;
    }
    return 0;
}
