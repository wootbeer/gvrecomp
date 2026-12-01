#ifndef GVR_PROGRAM_H
#define GVR_PROGRAM_H

#include <stdbool.h>

/* The programs this build can run. GunValkyrie has one, default.xbe;
 * the table is kept (from Orta Recomp, which had two) so a second program
 * would slot in the same way. Its generated code links in under
 * gunvalkyrie_recomp_lookup... (src/guest/gunvalkyrie_names.h). */
typedef enum gvr_program {
    GVR_PROGRAM_MAIN,   /* default.xbe: GunValkyrie */
    GVR_PROGRAM_COUNT
} gvr_program;

/* "gunvalkyrie": --program and the logs. */
const char *gvr_program_name(gvr_program p);
/* Parse a name; false if it is none of them. */
bool gvr_program_from_name(const char *name, gvr_program *out);
/* Its XBE in the game files: "default.xbe". */
const char *gvr_program_xbe(gvr_program p);
/* Image hash of the XBE it was generated from, or NULL when this build does
 * not have it. */
const char *gvr_program_built_from(gvr_program p);

/* The program the guest runs: recomp_lookup and recomp_lookup_manual, which
 * the kernel layer calls (thread starts, APCs, callbacks), go to its tables.
 * Set before gvr_guest_init. */
void gvr_program_select(gvr_program p);
gvr_program gvr_program_active(void);

#endif
