/* gamez_wrap.c  CVS2_GAMEZ: linked into each game program's relocatable, where ld -r --wrap (CMakeLists) sends the
   calls from other modules to these, so that gamez_host.c times the routines. Each takes and passes on four words:
   none of the routines has a float argument or result, and four words cover what each takes. */

#include "gamez.h"

#define WRAP(name)                                                                                                     \
    int __real_##name(int a, int b, int c, int d);                                                                     \
    int __wrap_##name(int a, int b, int c, int d) {                                                                    \
        int r;                                                                                                         \
        gamez_in(GZH_##name);                                                                                          \
        r = __real_##name(a, b, c, d);                                                                                 \
        gamez_out();                                                                                                   \
        return r;                                                                                                      \
    }

GAMEZ(WRAP)

/* the work lists' routines, a zone for each list */
#define WRAP_LIST(name, zone)                                                                                          \
    void __real_##name(unsigned char list);                                                                            \
    void __wrap_##name(unsigned char list) {                                                                           \
        gamez_in(zone + (list & (GZH_LISTS - 1)));                                                                     \
        __real_##name(list);                                                                                           \
        gamez_out();                                                                                                   \
    }

WRAP_LIST(Work_move, GZH_MOVE)
WRAP_LIST(Hitck_move, GZH_HITCK)
WRAP_LIST(Work_trans, GZH_TRANS)
