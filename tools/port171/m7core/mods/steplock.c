/* m7core module steplock (1.7.1): the K16 step-lock audio part k16_work/bento_controls/step_lock_audio.c from the
 * translated tree (lock_pending / lock_route / lock_queue / sends_begin / sends_end, called by the other modules through
 * apisyms/lock_api.h). Its own K16 hook sites (step_locks.py) are package 3 item 3. GPL-3.0-or-later. */
#include "m7core_api.h"
#include "step_lock_audio.c"
