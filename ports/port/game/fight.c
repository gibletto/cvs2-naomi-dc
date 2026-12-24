/*
 * fight.c  The fight's state copied from the running program's works, for the OSC output (port/sdl/osc.c) and
 * netplay's auto delay (port/net/net_play.c) and finished games (port/net/net_report.c).
 * Built into each game program with its own headers, so the Dreamcast's larger PLAYER_WORK is read right.
 * Written for this port.
 */

#include "naomi_host.h"
#include "work.h"

void host_fight(HOST_FIGHT* f) {
    int i, k;
    for (i = 0; i < 2; i++) {
        const PLAYER_WORK* w = &player_work[i];
        HOST_FIGHTER* p = &f->pl[i];
        p->vitality = w->damage_new;
        p->vital_max = w->damage_max;
        p->gauge = w->sp_gauge;
        p->be_flag = w->be_flag;
        p->pl_type = w->pl_type;
        p->groove_no = w->pl_ism_flag;
        p->groove_type = w->gauge_type;
        p->cpu_flag = w->pl_enemy_flag;
        p->round_win_cnt = w->round_win_cnt;
        p->guard_point = w->guard_point;
        p->stun_point = w->stun_point;
        p->stun_max = w->stun_max;
        p->ko_flag = w->pl_dead_vc;
        p->max_timer = w->power_up_flag;
        p->orig_combo_timer = w->oricom_flag;
        p->combo_most = w->combo_max_cnt;
        p->pl_color = w->pl_color;
        p->colors = w->table_bin != NULL ? (const uint16_t*)w->table_bin->bin_plt : NULL;
        p->team_no = w->team_no;
        p->team_cnt = w->team_cnt;
        for (k = 0; k < 4; k++) {
            int m = k < w->team_cnt ? w->team_order[k] : -1;
            p->team_type[k] = m >= 0 && m < 4 ? w->team_pl_type[m] : -1;
            p->team_ratio[k] = m >= 0 && m < 4 ? w->team_ratio[m] + 1 : 0;
            p->member_type[k] = w->team_pl_type[k];
            p->member_color[k] = w->team_color[k];
        }
    }
    f->round_time = SystemWork.round_timer0;
    f->round_no = SystemWork.round;
    f->round_over = SystemWork.round_clr_flag;
    f->time_over = SystemWork.time_over_flag;
    f->winner = SystemWork.win_player;
    f->round_result = SystemWork.ko_status;
    f->battle_type = SystemWork.battle_type;
    f->versus = SystemWork.vs_flag;
    f->decided = player_work[0].win_flag != 0;
    f->game_won = SystemWork.stage_clr_flag & 3;
    f->finish = SystemWork.akebono_type;
}
