/* draw_wrap.c  Linked into each game program's relocatable, where ld -r --wrap (CMakeLists) sends the main loop's
   calls to the game's drawing here: GameTrans and SysTrans2 run the frame's draw routines, and nothing else. A frame
   replayed after a rollback isn't shown, so drawing is skipped then (state_resim_nodraw). The routine profilers
   (CVS2_GAMEZ, the 3DS's CVS2_PROF_GAMEZ) time them here too. */

#include "naomi_state.h"
#ifdef CVS2_GAMEZ
#include "../sys/gamez.h"
#define IN(zone) gamez_in(GZH_##zone)
#define OUT() gamez_out()
#elif defined(CVS2_PROF_GAMEZ)
#include "../ctr/ctr_gamez.h"
#define GZ_GameTrans GZ_SYS_TRANS
#define GZ_SysTrans2 GZ_SYS_TRANS2
#define IN(zone) gamez_in(GZ_##zone)
#define OUT() gamez_out()
#else
#define IN(zone)
#define OUT()
#endif

static int skip = -1;

static int drawn(void) {
    if (skip < 0) {
        skip = state_resim_nodraw();
    }
    return !(board_resim && skip);
}

void __real_GameTrans(void);
void __wrap_GameTrans(void) {
    if (drawn()) {
        IN(GameTrans);
        __real_GameTrans();
        OUT();
    }
}

void __real_SysTrans2(void);
void __wrap_SysTrans2(void) {
    if (drawn()) {
        IN(SysTrans2);
        __real_SysTrans2();
        OUT();
    }
}
