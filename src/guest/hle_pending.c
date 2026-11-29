/*
 * What src/hle/ will provide once its hooks are re-addressed for
 * GunValkyrie (docs/hle-port.md). Each function here goes away when the
 * file that defines it (Mad Dash's, in src/reference/maddash/) moves to
 * src/hle/.
 */

void gvr_dsound_reboot(void);

/* dsound_hle.c: its state starts over at an
 * in-place reboot (relaunch.c). Nothing to reset yet. */
void gvr_dsound_reboot(void) {}
