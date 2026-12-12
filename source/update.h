#pragma once
#include <stdbool.h>

/* Updates from the GitHub releases: a signed update.txt names the newest build and the
 * SHA-256 of its files; a newer one is downloaded and installed over this copy. */
typedef enum {
    UPD_IDLE,        /* not checked yet */
    UPD_CHECKING,
    UPD_LATEST,      /* nothing newer, or the check failed (update_msg says which) */
    UPD_AVAILABLE,   /* update_tag() is newer than this build */
    UPD_INSTALLING,
    UPD_DONE,        /* installed: the app must be closed and opened again */
    UPD_FAILED,      /* the install failed (update_msg says why); this copy is untouched */
} UpdState;

/* asks GitHub in the background; cia: running from the HOME Menu, else path is the .3dsx (argv[0], may be NULL) */
void update_check(bool cia, const char *path);
void update_install(void);      /* UPD_AVAILABLE only */
void update_cancel(void);       /* at exit: stops the check or the install at the next chunk */
UpdState update_state(void);
bool update_busy(void);         /* a thread is in libcurl: checking or installing */
/* while installing: bytes downloaded, the file's size (0 until it starts) and bytes per second */
void update_bytes(unsigned *got, unsigned *size, unsigned *bps);
const char *update_tag(void);
const char *update_msg(void);
