/*
 * bt_kinds.h -- what kind each paired device is, by its class of device. A link key does not
 * say, and the class is only heard when the device calls or is found by a scan, so it is kept
 * in a file (bt_keyfile.c). Host-tested: tests/test_kinds.c.
 */
#ifndef OS9BT_KINDS_H
#define OS9BT_KINDS_H

#define BT_KINDS_MAX    16
#define BT_KIND_AUDIO   0x240404UL      /* for one whose class was never heard */
#define BT_KIND_HID     0x002500UL

typedef struct { unsigned long hi, lo, cod; } BTKind;

/* Any level. A class of 0 says nothing and is ignored. */
void BT_KindNote(const unsigned char *addr6, unsigned long cod);
/* The same, unless something is known already. */
void BT_KindGuess(const unsigned char *addr6, unsigned long cod);

/* Is headphones or a speaker paired? One of unknown kind counts: better an output too many. */
int  BT_AudioPaired(void);

/* For the file. */
extern BTKind        gKinds[BT_KINDS_MAX];
extern int           gKindCount;
extern volatile int  gKindsDirty;

/* bt_keyfile.c, task level */
void BT_KindsLoad(void);
void BT_KindsFlushIfDirty(void);

#endif
