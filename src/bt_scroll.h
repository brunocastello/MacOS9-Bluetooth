/* bt_scroll.h -- scrolling the window under the pointer. See bt_scroll.c. */
#ifndef OS9BT_SCROLL_H
#define OS9BT_SCROLL_H

/* Interrupt level. */
void BT_ScrollBy(short lines);          /* positive is up */
int  BT_ScrollHolding(void);            /* the arrow is held: leave the pointer alone */
void BT_ScrollRelease(void);

/* Task level. */
void BT_ScrollServiceAtTask(void);
void BT_ScrollFinalize(void);

#endif
