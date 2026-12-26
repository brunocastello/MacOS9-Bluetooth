/*
 * bt_scroll.c -- Mac OS 9 has no scroll wheel event, so the window under the pointer is
 * scrolled the way a hand would do it: by holding down an arrow of its scroll bar.
 *
 * An event filter (jGNEFilter) runs inside the program in front whenever it asks for an event.
 * When it is about to be told "nothing happened", the filter looks for the vertical scroll bar
 * beside the pointer and hands it a mouse click on that bar's arrow. For as long as the arrow
 * is held, the low-memory mouse position and button say so; the pointer on the screen is not
 * redrawn and stays put. A timer lets go, always, whatever the program does.
 *
 * The filter is installed by the first scroll, so a Mac whose mouse has no wheel never has it.
 */
#include <Controls.h>
#include <ControlDefinitions.h>
#include <Events.h>
#include <LowMem.h>
#include <MacMemory.h>
#include <MacWindows.h>
#include <Processes.h>
#include <Quickdraw.h>
#include <Timer.h>
#include "bt_a2dp.h"
#include "bt_avshare.h"
#include "bt_defer.h"
#include "bt_scroll.h"

#define kTickMs     16
#define kLineTicks  2           /* of the timer, for one line */
#define kMinTicks   6           /* shorter and a busy program would miss the click */
#define kMaxTicks   180         /* three seconds */
#define kMaxLines   30          /* still owed */
#define kStaleTicks 30UL        /* half a second: the program was busy, forget it */

static volatile long          gPend;        /* lines owed, signed */
static volatile unsigned long gPendAt;
static volatile int           gDown;        /* the arrow is held */
static int                    gDir, gTicks;
static Point                  gArrow, gWas;

static TMTask                 gTM;
static TimerUPP               gTimerUPP;
static GetNextEventFilterUPP  gFilterUPP, gOld;
static int                    gReady, gFailed;
static unsigned long          gSaid;

/* Six bytes of 68k code, "push the long at +8, return", and that long: where to go. Other
 * filters may have been put in front of ours by the time the driver goes away, so this block
 * stays for ever and is then pointed at whoever came before. */
static unsigned short        *gStub;

/* What happened, once: the log is short. */
static void Say(unsigned long what)
{
    if (gSaid & (1UL << what)) return;
    gSaid |= 1UL << what;
    BT_AvLog(kAvLogScroll, what);
}

/* ---- interrupt level ---- */

int BT_ScrollHolding(void) { return gDown; }

void BT_ScrollRelease(void)
{
    Point now;
    if (!gDown) return;
    gDown = 0;
    LMSetMouseButtonState(0x80);
    (void)PostEvent(mouseUp, 0);
    /* Another mouse may have moved the pointer meanwhile. */
    now = LMGetMouseLocation();
    if (now.h == gArrow.h && now.v == gArrow.v) LMSetMouseLocation(gWas);
}

static pascal void ScrollTick(TMTaskPtr tm)
{
    if (!gDown) return;
    gTicks++;
    if (gTicks % kLineTicks == 0 && gPend * gDir > 0) gPend -= gDir;
    if (gTicks >= kMaxTicks || (gTicks >= kMinTicks && gPend * gDir <= 0)) {
        BT_ScrollRelease();
        return;
    }
    PrimeTime((QElemPtr)tm, kTickMs);
}

void BT_ScrollBy(short lines)
{
    long want = gPend;
    if (lines == 0 || gFailed) return;
    if (want * lines < 0) want = 0;             /* the other way: at once */
    want += lines;
    if (want > kMaxLines)  want = kMaxLines;
    if (want < -kMaxLines) want = -kMaxLines;
    gPend   = want;
    gPendAt = TickCount();
    if (!gDown) BT_DeferRequest();              /* to install, and to wake the program */
}

/* ---- inside the program in front ---- */

static int IsBar(ControlRef c, const Rect *r)
{
    return (**c).contrlVis != 0 && (**c).contrlHilite < 254
        && r->right - r->left >= 10 && r->right - r->left <= 20 && r->bottom - r->top >= 48;
}

/* The arrow's place, in the window's coordinates. Both arrows may be at one end. */
static int ArrowOf(ControlRef c, const Rect *r, short part, Point *at)
{
    static const short kFrom[] = { 8, 24 };
    short i;
    at->h = (short)((r->left + r->right) / 2);
    for (i = 0; i < 2; i++) {
        at->v = (short)(part == kControlUpButtonPart ? r->top + kFrom[i] : r->bottom - kFrom[i]);
        if (TestControl(c, *at) == part) return 1;
    }
    for (i = 0; i < 2; i++) {
        at->v = (short)(part == kControlUpButtonPart ? r->bottom - kFrom[i] : r->top + kFrom[i]);
        if (TestControl(c, *at) == part) return 1;
    }
    return 0;
}

/* The nearest bar to the right of the pointer and level with it, else any bar. */
static int FindArrow(WindowRef w, Point mouse, short part, Point *at)
{
    ControlRef c = (ControlRef)((WindowPeek)w)->controlList;
    long       best = 0x7FFFFFFFL;
    int        n;
    for (n = 0; c != NULL && n < 300; n++, c = (**c).nextControl) {
        Rect  r = (**c).contrlRect;
        Point p;
        long  far = (long)r.right - mouse.h;
        if (!IsBar(c, &r)) continue;
        if (far < 0) far = 20000L - far;
        if (mouse.v < r.top || mouse.v >= r.bottom) far += 50000L;
        if (far >= best || !ArrowOf(c, &r, part, &p)) continue;
        best = far;
        *at = p;
    }
    return best != 0x7FFFFFFFL;
}

static int InFront(void)
{
    ProcessSerialNumber me, front;
    Boolean same = 0;
    return GetCurrentProcess(&me) == noErr && GetFrontProcess(&front) == noErr
        && SameProcess(&me, &front, &same) == noErr && same;
}

static void Press(EventRecord *e, Boolean *result)
{
    WindowRef w = NULL;
    GrafPtr   port;
    Point     mouse = LMGetMouseLocation(), local = mouse, at;
    long      want = gPend;
    short     where;
    int       found = 0;

    if (!InFront()) return;
    if (TickCount() - gPendAt > kStaleTicks || (LMGetMouseButtonState() & 0x80) == 0) {
        gPend = 0;
        return;
    }
    where = FindWindow(mouse, &w);
    if (w != NULL && (where == inContent || where == inGrow) && ((WindowPeek)w)->hilited) {
        GetPort(&port);
        SetPort((GrafPtr)w);
        GlobalToLocal(&local);
        found = FindArrow(w, local, want > 0 ? kControlUpButtonPart : kControlDownButtonPart, &at);
        if (found) LocalToGlobal(&at);
        SetPort(port);
    }
    if (!found) { gPend = 0; Say(kScrollNoBar); return; }

    gWas   = mouse;
    gArrow = at;
    gDir   = want > 0 ? 1 : -1;
    gTicks = 0;
    LMSetMouseLocation(at);
    LMSetMouseButtonState(0);
    gDown  = 1;
    PrimeTime((QElemPtr)&gTM, kTickMs);

    e->what       = mouseDown;
    e->message    = 0;
    e->when       = TickCount();
    e->where      = at;
    e->modifiers &= (EventModifiers)~btnState;  /* set means up */
    *result       = 1;
    Say(kScrollPressed);
}

static void ScrollFilter(EventRecord *e, Boolean *result)
{
    if (gPend != 0 && !gDown && e != NULL && e->what == nullEvent && !*result) Press(e, result);
    if (gOld != NULL) InvokeGetNextEventFilterUPP(e, result, gOld);
}

/* ---- task level ---- */

static void PointStub(const void *to)
{
    /* With nobody before us: at its own RTS. */
    *(volatile unsigned long *)(gStub + 4) = (unsigned long)(to != NULL ? to : gStub + 2);
}

static void Install(void)
{
    static const unsigned short kCode[4] = { 0x2F3A, 0x0006, 0x4E75, 0x4E71 };

    gFailed    = 1;                             /* until all of it is there; tried once */
    gTimerUPP  = NewTimerUPP(&ScrollTick);
    gFilterUPP = NewGetNextEventFilterUPP(&ScrollFilter);
    gStub      = (unsigned short *)NewPtrSys(12);
    if (gTimerUPP == NULL || gFilterUPP == NULL || gStub == NULL) { Say(kScrollNoMemory); return; }
    BlockMove(kCode, gStub, sizeof kCode);
    gTM.tmAddr     = gTimerUPP;
    gTM.tmWakeUp   = 0;
    gTM.tmReserved = 0;
    InsTime((QElemPtr)&gTM);
    gOld = LMGetGNEFilter();
    PointStub(gFilterUPP);
    LMSetGNEFilter((GetNextEventFilterUPP)gStub);
    gReady  = 1;
    gFailed = 0;
    Say(kScrollReady);
}

void BT_ScrollServiceAtTask(void)
{
    ProcessSerialNumber front;
    if (gPend == 0 || gDown) return;
    if (!gReady) { if (gFailed) return; Install(); }
    /* It may be asleep until something happens. */
    if (gReady && GetFrontProcess(&front) == noErr) (void)WakeUpProcess(&front);
}

void BT_ScrollFinalize(void)
{
    if (!gReady) return;
    gPend   = 0;
    gFailed = 1;
    BT_ScrollRelease();
    PointStub(gOld);
    if ((void *)LMGetGNEFilter() == (void *)gStub) LMSetGNEFilter(gOld);
    RmvTime((QElemPtr)&gTM);
    gReady = 0;
    DisposeTimerUPP(gTimerUPP);
    DisposeGetNextEventFilterUPP(gFilterUPP);
    gFailed = 0;                /* the adapter may come back */
}
