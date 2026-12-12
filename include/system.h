/* The system: SYSTEM_WORK, the switches, the settings, and the routines of system.c and of the
   frame's other system modules. */
#ifndef SYSTEM_H
#define SYSTEM_H

#include "types.h"
#include "key.h"
#include "fighter.h"

/* the game's second version, the Dreamcast's and the US disc's: what they changed in the first,
   the Japanese arcade disc's (its fixes and balance) */
#if defined( TARGET_DC ) || defined( TARGET_US )
#define CVS2_REV2
#endif

/* an address in main RAM, which the Dreamcast's code reaches through 0x8c000000 */
#ifdef HOST_PORT	/* wherever the host has the RAM */
#define RAM_ADRS( adrs )	( ( adrs ) - 0x0c000000 + HOST_RAM_BASE )
#elif defined( TARGET_DC )
#define RAM_ADRS( adrs )	( ( adrs ) + 0x80000000 )
#else
#define RAM_ADRS( adrs )	( adrs )
#endif
#ifdef HOST_PORT
extern int host_unlock ;	/* the host's unlock = all: every character in each game, and on the Dreamcast the hidden stages and the options' secrets too */
extern int host_framedata ;	/* the host's frame data readout (disp.c's framedata_move): 1 shows each fighter's last move's startup, active and recovery frames and its advantage */
extern int host_inputs ;	/* the host's input history (disp.c's inputs_move): 1 shows each side's last frames' stick and buttons */
extern int host_hitboxes ;	/* the host's hitbox overlay (disp.c's hitbox_disp): 1 draws the boxes the hit checks use */
extern int host_cheats ;	/* the host's cheats: bits 1 vitality, 2 gauge, 4 clock, kept full for both sides (s_play.c's cheat_apply) */
extern int host_english ;	/* the host's language = en: the Dreamcast's English patch */
#endif

/* what is kept in main RAM from the start (sys_data_load) */
#define SYS_SPR_ADRS	RAM_ADRS( 0x0c488800 )	/* the system's sprites (sys_spr_thd) */
#define SYS_FONT_ADRS	RAM_ADRS( 0x0c48a180 )	/* and its font (sys_font_thd) */
#define COMMON_TEX_ADRS	RAM_ADRS( 0x0c4aa1a0 )	/* the common models' textures, packed (scene 7) */
#define COMMON_OBJ_ADRS	RAM_ADRS( 0x0c4de120 )	/* and the models (common_head) */
#define JOIN_TEX_ADRS	RAM_ADRS( 0x0c4def60 )	/* the textures of join_head's models */
#define JOIN_OBJ_ADRS	RAM_ADRS( 0x0c4e6f60 )	/* and the models (scene 21) */
#define FADE_TEX_ADRS	RAM_ADRS( 0x0c4f17e0 )	/* the textures of fade_head's models */
#define FADE_OBJ_ADRS	RAM_ADRS( 0x0c4f37e0 )	/* and the models (scene 9) */
#define CHAR_LZ_ADRS	RAM_ADRS( 0x0df30000 )	/* the characters' packed data, read from the ROM */
#define VERTEX_BUFF_ADRS	0x0cf00000	/* the library's vertex buffers, by the same address on both */
#define CFG_WORK_ADRS	RAM_ADRS( 0x0c480000 )	/* the work of the console's settings */

/* the switches of one side (Psw), or of the cabinet */
typedef struct SW_WORK {
	Uint16	new;		/* 000: held */
	Uint16	old;		/* 002: held the frame before */
	Uint16	on;		/* 004: newly pressed */
	Uint16	off;		/* 006: newly released */
	Uint16	trg_r;		/* 008: a pad's right trigger */
	Uint16	trg_l;		/* 00a: and its left */
	Sint16	a_x;	/* 00c: a pad's stick */
	Sint16	a_y;
	Uint16	repeat;		/* 010: held keys given again while they repeat (CS_key_repeat) */
	Uint16	repeat_count;	/* 012: the frames they have been held */
} SW_WORK;

typedef struct SYSTEM_WORK {
	Sint8	r_no_0;	/* 000: the system task running: 3 the test menu */
	Sint8	r_no_1;	/* 001: the task's step */
	Sint8	r_no_2;	/* 002: the scene */
	Sint8	r_no_3;	/* 003: the scene's step */
	Sint8	r_no_4;	/* 004: the step within it */
	Sint8	r_no_5;	/* 005: the step within r_no_4 */
	Sint8	r_no_6;	/* 006: the step within r_no_5 */
	Sint8	r_no_7;	/* 007: in the opening's third part, the cut shown */
	Sint16	cnt_0;		/* 008: the scene's first timer: frames left in the opening's parts and fades */
	Sint16	cnt_1;		/* 00a: the second */
	Sint16	cnt_2;		/* 00c: the third: frames counted in the opening's parts */
	Sint16	cnt_3;		/* 00e: the fourth: the select's frames left to choose; on the Dreamcast, the mode menu's frames until its cursor moves again */
	Sint16	cnt_4;		/* 010: the fifth, cleared with the others: on the Dreamcast, the frames of the select's fades; in the mode menu, set while a mode's choices are open */
	Sint16	cnt_5;		/* 012: the sixth: the talks' line or camera key; on the Dreamcast, the network mode's choice */
	Sint16	cnt_6;		/* 014: the seventh: the talks' frames to the next key */
	Sint16	cnt_7;		/* 016: the eighth: in the credits, set once their models are shown (ROLL_OBJ); on the Dreamcast, the mode menu's music is started again */
	Sint32	system_timer;	/* 018: counts every vertical blank */
	Sint32	game_timer;		/* 01c: counts the select's and the fight's frames, from the fight's start; its low bits pick the select's music and random characters */
	Sint8	test_test_flag;	/* 020: cleared by System_Init; never read */
	Uint8	unk_21;
	Sint8	no_bgm_flag;	/* 022: while set, songs don't start */
	Sint8	unk_23;		/* 023: cleared by System_Init */
	Sint8	stop_flag;	/* 024: holds the system task for a frame */
	Uint8	monitor_31k;	/* 025: 1 on a 31 kHz monitor (the system flag's DisplayMode, a VGA cable) */
	Sint8	demo_loop_cnt;		/* 026: the attract's turn: odd shows the demo's fight and the second ranking (by wins), even the first; the name entry sets the ranking to show */
	Sint8	next_demo_no;		/* 027: the attract's step to start at, once: 1 or 3 after a game over, 5 after the Dreamcast's reset or its mode menu, 6 at its power on */
	Sint32	sys_transnum;		/* 028: counts the sprites drawn */
	Sint8	player_flag;	/* 02c: the sides that started the game, a bit each; on the Dreamcast also the sides that may cancel (cs_player_flag's copy) */
	Sint8	cs_player_flag;		/* 02d: on the Dreamcast, the sides that may pause, a bit each; tested with a fighter's pl_flag */
	Sint8	no_attend_flag;	/* 02e: while set, no side can join or continue: set as a round starts */
	Sint8	country_flag;	/* 02f: the system flag's Country (0 Japan); picks the narrator's last line in the opening */
	Sint8	game_status;	/* 030: what the machine is doing (PLAY_INIT ...) */
	Sint8	monitor_type;	/* 031: the cable: 1 as the work starts; 0 VGA, 1 NTSC, 2 PAL (syCblCheck) on the Dreamcast; 0 on the arcade */
	Sint8	here_busy_flag;		/* 032: a side has joined mid-fight: the fight holds while it comes in */
	Sint8	here_r_no;		/* 033: the step of a side's joining the fight (here_demo_jmp) */
	Sint8	pass_open;		/* 034: the password's level, as conf_pass_lv_get gives it from pass_lv: 0 none, and the match is then ratio; else the attract shows the match's kind, and 3 opens the arcade's code */
	Sint8	pass_lv;		/* 035: a setting, conf_pass_lv */
	Sint8	event_flag;		/* 036: both sides start a game together; on the Dreamcast, set as the network game's fight starts, and as versus starts */
	Sint8	nando0;		/* 037: the difficulty setting, copied to nando1 as the game starts */
	Sint8	timer_level;		/* 038: the time speed setting */
	Sint8	timer_type;		/* 039: 2; on the Dreamcast, 3 as the training starts */
	Sint8	damage_level;		/* 03a: the damage's level: 0 low to 3 high */
	Sint8	sound_type;		/* 03b: the stereo setting */
	Sint8	demo_sound;	/* 03c: the attract's sound: 0 none, 2 lower */
	Sint8	turbo_mode;		/* 03d: the game speed setting */
	Sint8	continue_on;		/* 03e: the continue setting; on the Dreamcast, cleared as the network game's fight starts, and as a mode starts */
	Sint8	here_disable;		/* 03f: and set; in the arcade, a second side may not join the first's start */
	Uint8	vms_mode;		/* 040: the C-PANEL USE setting */
	Uint8	unk_41;		/* 041 */
	Sint8	vm_busy_flag;	/* 042: set while a card task runs; on the Dreamcast it holds back the way out */
	Sint8	sd_pause_flag;	/* 043: on the Dreamcast, the sound is held */
	Uint8	sys_dummy44;	/* 044: spare */
	Sint8	continue_timer;		/* 045: the continue's count, as shown */
	Sint8	cs_mode_flag;		/* 046: on the Dreamcast, the mode chosen in the mode menu (HOME_ARCADE ...) */
	Uint8	adjust_flag;	/* 047: CS_Option_Work.adjust_flag1 as the options are set, before the screen's place (CS_ConfigSet); 0 in the arcade; never read */
	Sint16	here_timer;		/* 048: the frames left in the joining's step (here_demo_jmp) */
	Sint8	auto_drive;		/* 04a: on the Dreamcast, the memory card used: its port times 2 and its slot */
	Uint8	auto_check_out;		/* 04b: on the Dreamcast, 1 once the card the file is on (auto_drive) has been taken out */
	Uint8	auto_load_ok;		/* 04c: on the Dreamcast, 1 while the game's file is on the card at auto_drive: loaded or made at the boot, or saved */
	Sint8	replay_status;		/* 04d: on the Dreamcast, the replay (REPLAY_PLAY ...) */
	Sint8	battle_type;		/* 04e: the match's kind (BATTLE_RATIO ...); on the Dreamcast, chosen in the mode menu */
	Uint8	unk_4f;
	Uint32	card_bit;		/* 050: on the Dreamcast, the ports with a memory card at the boot's check, a bit each */
	Sint8	nando1;		/* 054: the difficulty for the game (nando0's copy) */
	Sint8	demo_init_load;		/* 055: the attract's files are in memory: 1 its scenes', 2 also its demo's; cleared as a game starts and by the Dreamcast's reset */
	Sint8	start_char[2];	/* 056: on the Dreamcast, each side's character to start the select's cursor on, below 0 none */
	Sint8	demo_rank_type;		/* 058: the match kind whose ranking the attract shows; the arcade's turns 0 to 2, the Dreamcast's by demo_rank_cnt */
	Sint8	back_load_flag;		/* 059: the files are read as each scene needs them, at the places the Dreamcast's smaller memory has: 1 on the Dreamcast, 0 on the arcade */
	Sint8	demo_rank_cnt;		/* 05a: on the Dreamcast, the turn of the match kinds the attract's ranking shows, 0 to 2 */
	Uint8	unk_5b;
	Uint8	patch_ver[2];	/* 05c: on the Dreamcast, the downloaded patches' version (net_patch_start), shown in the attract */
	Uint8	unk_5e[0x100 - 0x5e];
	Sint8	stage;	/* 100: the fight on the route (in survival, the wins); starts the half cleared for each game (SYS_HALF), on the Dreamcast also as a mode starts */
	Sint8	round;	/* 101: the round, from 0; stage 4's light changes from the second, stage 7's from the third */
	Sint8	nando;	/* 102: the computer's level of play, 0 to 31 */
	Sint8	entry_flag;	/* 103: the sides that play, a bit each (tested with a fighter's pl_flag); 1 swaps the sides' pictures in scene 33; on the Dreamcast, the sides that may pause in modes 0 to 2 */
	Sint8	sanka_flag;	/* 104: the sides that have joined and not yet been through the select, a bit each */
	Sint8	entry_buff;	/* 105: entry_flag as the fight starts; on the Dreamcast, a side that continues goes back to the select only if it was one of them */
	Sint8	stage_clr_flag;	/* 106: the sides that have won the match, a bit each (stage 7 lights their members' marks) */
	Sint8	round_clr_flag;	/* 107: the round is over: the clock ran out or a fighter was beaten; the gauges at their max don't run down */
	Sint8	next_ending;	/* 108: the game's ending was reached */
	Sint8	ending_type;	/* 109: the ending's kind: the credits' pace, and from 3 its bonus */
	Sint8	one_coin_flag;	/* 10a: a side has joined the game */
	Sint8	cont_condition;	/* 10b: the sides in the continue count, a bit each */
	Sint16	round_timer0;	/* 10c: the clock's seconds left */
	Sint16	round_timer1;	/* 10e: the frames left of the clock's count */
	Uint8	vs_flag;	/* 110: a versus: both sides human, the event, and on the Dreamcast versus and training */
	Sint8	win_player;	/* 111: the side that won the round, then the match, or -1 none; whose team is shown */
	Sint8	name_entry_off;	/* 112: the name entry waits; on the Dreamcast, set as survival's end starts */
	Sint8	pit_y;	/* 113: the line the entry's messages are printed on */
	Sint8	final_round_flag;	/* 114: the round is the match's last: a single match's last possible round, or both sides on their last member; its call, stage 7's light and some entrances */
	Sint8	first_attack;	/* 115: the side that struck the round's first hit, plus 1; 0 none yet */
	Sint8	first_flag;	/* 116: the fight's frame is drawn: 0 for one run again at once (turbo_flag); never read */
	Sint8	turbo_speed;	/* 117: 0, or 3, 5, 6 or 7 by the game speed setting */
	Sint8	turbo_flag;	/* 118: the fight's frame runs again at once */
	Sint8	turbo_count;	/* 119: the frames to the next extra one */
	Sint8	turbo_cnt2;	/* 11a: the frames between extra ones */
	Sint8	akebono_type;	/* 11b: the round's finishing hit, the kind of its finish effect */
	Sint16	akebono_timer;	/* 11c: the frames left of the round's finish, 110 from its finishing blow (akebono_pull), its effects shown; -1 while the fighters are hidden (gouki_mp_on) */
	Sint8	cpu_here_flag;	/* 11e: the next match is against a hidden fighter (CpuHereCheck) */
	Sint8	boss_talk_no;	/* 11f: the boss talk, by the boss: 0 to 3 for characters 13, 25, 45 and 46; under 2, one skipped fades to red */
	Uint32	stage_timer;	/* 120: the fight's frames, from the round's start, up to 0xfffffff0 */
	Sint8	slow_busy_flag;	/* 124: while set the fighters don't move */
	Sint8	slow_timer0;	/* 125: a heavy hit's slow motion: the fighters' frames left to run slowly */
	Sint8	slow_timer1;	/* 126: the frames the fighters hold before the next */
	Sint8	slow_timer2;	/* 127: and between the rest */
	Uint8	easy_sel_flag;	/* 128: on the Dreamcast, the game's select is the home one (EasySelectMainMove), not the arcade's (SelectMainMove): in every mode but the arcade, where the option sets it */
	Sint8	easy_continue;	/* 129: on the Dreamcast, a side continuing goes back to the character select, not straight to the fight */
	Sint8	round_mode;	/* 12a: the rounds that win a single match: 2, or on the Dreamcast the option's; 0 in a team match */
	Sint8	fix_mode;	/* 12b: the members of a team: 1 a single match, 3 3 on 3, 0 as many as the ratio gives */
	Sint8	act_type[2];	/* 12c: on the Dreamcast, each side's player kind */
	Sint8	guard_type[2];	/* 12e: each side's guard setting (the training's): 1 after the first hit, 2 always, NO_GUARD never */
	Sint8	super_type[2];	/* 130: each side's gauge setting: 1 filled as the round starts, 2 refilled, 3 kept full by the groove */
	Sint8	life_type[2];	/* 132: each side's vitality setting: 1 kept at its pinch and refilled, 2 refilled, 3 no damage; none of them can be beaten */
	Uint8	unk_134;
	Sint8	pause_disable;	/* 135: on the Dreamcast, no pause */
	Sint8	training;	/* 136: set to keep the vitality from going below 0 (the Dreamcast's) */
	Sint8	same_char;	/* 137: on the Dreamcast, a side's members may be the same character */
	Uint8	ex_col_flag;	/* 138: on the Dreamcast, the extra colours may be chosen */
	Uint8	edit_groove_flag;	/* 139: on the Dreamcast, the edited grooves may be chosen */
	Sint8	pit_off_flag;	/* 13a: the fight's gauges, names and 2D lists are not shown: in the attract's demo, and on the Dreamcast by an option */
	Sint8	time_over_flag;	/* 13b: the clock ran out */
	Uint8	draw_game_flag;	/* 13c: cleared as a round starts (round_work_init); never read */
	Sint8	appear_skip;	/* 13d: the fighters start standing, without their entrances (pl_to_normal): in the attract's demo and the Dreamcast's training */
	Sint8	game_demo_flag;	/* 13e: no fighting: before the round's call to fight, and once a fighter is beaten */
	Sint8	end_pl_id;	/* 13f: the match's winner as the game ends: whose team the credits show, and on the DC whose score the game over shows */
	Sint8	score_wait;	/* 140: set as each side's win pose ends, 1 the first side, 2 the second */
	Sint8	sys_grd_break;	/* 141: the frames before a broken guard is mended */
	Sint8	wait_appear_flag;	/* 142: while set, the works do not move (the effects' and fighters' moves return); nothing sets it */
	Sint8	ko_status;	/* 143: how the round ended, for its call: 0 a win, 1 both beaten, 2 a draw, 3 a win on time */
	Sint8	ko_na_request;	/* 144: the round's finish sound (0x8a, or 0x8b for finish type 1) has been made, once its slow motion ends */
	Sint8	complete_cnt;	/* 145: the straight wins in a row; the stage bonus gives 10000 for each */
	Sint8	complete_flag;	/* 146: the match was won straight: no member lost, or a single match in its last round */
	Sint8	last_enemy;	/* 147: the fighter the winner last beat; the boss of the win message, and on the Dreamcast the boss opened (45 Shin Gouki, 46 God Rugal) */
	Sint8	boss_demo_flag;	/* 148: the fight follows a talk: 1 with characters 13 or 25, 2 with 45 or 46 */
	Sint8	boss_set_flag;	/* 149: on the Dreamcast, the last boss was chosen straight away (boss_select_set), cleared by easy_boss_sel; never read */
	Sint8	sp_com_cnt[2];	/* 14a: each side's finishes by a super or a custom combo (finish_kind 2 to 4), to 99 */
	Sint8	charisma_cnt[2];	/* 14c: each side's finishes worth more than 50000 points (finish_kind 5), to 99 */
	Sint8	counter_ok[2];	/* 14e: on the Dreamcast, each side's counter hit setting (the training dummy's): 1 every hit, 2 at random */
	Sint16	pl_na_timer;	/* 150: the frames before another of the fight's sounds 0x8c to 0x8f (a slow start, an early special, a quarter of the vitality, a long combo) may be made, 300 each */
	Uint8	quick_msg_flag;	/* 152: on the Dreamcast, the network rule's quick messages (SerifuMove) */
	Uint8	rebattle_flag;	/* 153: on the Dreamcast, the network match has more games to come (ReBattle_Rule_Check) */
	Uint8	unk_154[0x158 - 0x154];
	Sint8	guard_gauge_mode[2];	/* 158: each side's guard gauge setting (the training's): 1 kept empty, 2 never broken */
	Sint8	talk_req;	/* 15a: bit 0 sends the next fight to the talk */
	Uint8	unk_15b;
	Sint32	game_play_time;	/* 15c: on the Dreamcast, survival's time, in frames */
	Sint8	handicap[2];	/* 160: on the Dreamcast, each side's handicap: its vitality in eighths, 8 none */
	Sint8	pic_no;	/* 162: the picture file to load, from file 123 */
	Sint8	battle_cnt;	/* 163: on the Dreamcast, the versus games played, to 99 */
	Sint32	use_player[2];	/* 164: on the Dreamcast, the characters that may be chosen, a bit each */
	Sint32	col_player[2];	/* 16c: on the Dreamcast, the characters whose extra colours may be chosen, a bit each */
	Sint8	groove_enable;	/* 174: on the Dreamcast, the grooves that may be chosen, a bit each, or 0 for all */
	Sint8	member_ratio;	/* 175: on the Dreamcast, each member's ratio plus one where fix_mode fixes the team; 0 gives 1 too */
	Sint8	new_open;	/* 176: on the Dreamcast, the secrets newly opened, a bit each, to be told and saved (8 by an ending passed over); 0x10 once the mode menu has its ninth mode */
	Uint8	demo_cut_flag;	/* 177: the talk was skipped with start (CheckDemoCut) */
	Sint8	name_ent_flag;	/* 178: the sides in the name entry, a bit each */
#ifdef CVS2_REV2
	Sint8	secret_stage;	/* 179: on the Dreamcast, the hidden stages that may be chosen, a bit each (stages 8 and 9) */
	Sint8	sp_em_cnt[2];	/* 17a: the computer's finishes of a super or more against each side (the Japanese arcade's at 179) */
#else
	Sint8	sp_em_cnt[2];	/* 179: the computer's finishes of a super or more against each side, to 99 */
	Uint8	unk_17b;
#endif
	Sint8	sp_kcom_cnt[2];	/* 17c: each side's finishes of a super or more in K-Groove, to 99 */
	Sint8	boss_tbl_no;	/* 17e: the hidden fighter fought: bit 0 which, from 2 the stronger boss after */
	Sint8	boss_mode_flag;	/* 17f: the side playing entered a code (its code_flag): no bosses or continues */
	Uint8	boss_stage;	/* 180: the stage before the hidden fighter's */
	Sint8	bgm_noreq_flag;	/* 181: the talk's music plays on into the fight, which doesn't start its own; cleared as a talk is skipped with its music faded */
	Sint8	sit_up_type[2];	/* 182: each side's safe fall, on the Dreamcast */
	Uint16	edit_pal[2][16];	/* 184: each side's palette line, a fighter's first from colour 8 on */
	Sint8	col_name[2][8];	/* 1c4: each side's edited colour's name, coded (no2code), on the Dreamcast */
#ifdef CVS2_REV2
	Sint16	ed_ability[2][2];	/* 1d4: each side's edited grooves' abilities, a bit each */
	Sint8	ed_gauge[2][2];	/* 1dc: and gauges, as a groove's number; 6 for none */
	Sint8	finish_status;	/* 1e0: how the round was won (bonus.c's kind, to 3), for the round's bonus */
#ifdef TARGET_DC
	Uint8	net_single;	/* 1e1: the network rule's single game */
	Uint8	net_no_record;	/* 1e2: and its results not kept */
	Uint8	unk_1e3;
#else
	Uint8	unk_1e1[0x1e4 - 0x1e1];
#endif
#else
	Sint16	ed_ability[2];	/* 1d4: each edited groove's abilities, a bit each */
	Sint8	ed_gauge[2];	/* 1d8: each edited groove's gauge, as a groove's number; 6 for none */
	Uint8	unk_1da[0x1e4 - 0x1da];
#endif
	Uint8	patch_ver_use[2];	/* 1e4: on the Dreamcast, the version of the patches the game uses (net_patch_init): a replay's own while one plays */
#ifdef CVS2_REV2
	Uint8	unk_1e6[0x204 - 0x1e6];
#else
	Uint8	unk_1e6[0x200 - 0x1e6];
#endif
} SYSTEM_WORK;
#define SYS_HALF	0x100	/* SystemWork is cleared in two halves: at power on, and for each game */

/* Sys->cs_mode_flag: the mode chosen on the Dreamcast's mode menu (always 0 in the arcade) */
#define HOME_ARCADE		0
#define HOME_SURVIVAL	1
#define HOME_VERSUS		2
#define HOME_TRAINING	3
#define HOME_GROOVE_EDIT	4	/* the grooves' edit */
#define HOME_NETWORK	5
#define HOME_COLOR_EDIT	6	/* the colours' edit */
#define HOME_REPLAY		7
#define HOME_OPTION		8

/* Sys->game_status: what the machine is doing */
#define PLAY_INIT	32	/* the power on */
#define PLAY_DEMO	64	/* the attract */
#define PLAY_GAME	96
#define PLAY_TEST	0x80	/* the test menu */

/* Sys->battle_type: the match's kind */
#define BATTLE_RATIO	0
#define BATTLE_SINGLE	1
#define BATTLE_3ON3		2

/* Sys->replay_status: on the Dreamcast, the replay */
#define REPLAY_PLAY	1	/* played back */
#define REPLAY_REC	2	/* recorded */
#define REPLAY_END	3	/* ended */

/* the settings in the EEPROM, as each country starts them (sys_set_tbl) */
typedef struct SYS_SET {
	Uint32	id;		/* 000: BOOK_ID */
	Sint8	country;	/* 004: the country again */
	Sint8	stereo, demo_sound_half, cont_enable, difficulty, damage_level, time_speed, game_speed;
	Sint8	vms_mode;	/* 00c: the C-PANEL USE setting */
	Sint8	event_flag, no_challenge_flag;
	Sint8	battle_type;	/* 00f: the BATTLE TYPE: 0 ratio, 1 3 on 3, 2 single match */
	Sint8	pass_lv;	/* 010: the test menu's password: the battle types it opens, 0 none */
	Sint8	unk_11;
} SYS_SET;

#ifdef TARGET_DC
/* the home game's pause: a side's start button, or its pad pulled out, holds the fight */
typedef struct PAUSE_WORK {
	Sint8	pause_flag;	/* 000: 1 or 2 the side that paused, bit 2 while a pad is pulled out */
	Sint8	player;		/* 001: a bit for each side that may pause */
	Uint8	screen_flag;		/* 002: the pause was asked for by the replay's end (mode 7): the menu says so */
	Sint8	erase_flag;	/* 003: the menu is hidden till a button is pressed (after page 12) */
	Sint8	pad[2];	/* 004: each side's pad was there the frame before */
	Sint8	info[2];		/* 006: what each side asks for: 1 its pad was pulled out, 2 it pressed start */
	Sint16	timer0;	/* 008: frames until the screen darkens */
	Sint16	timer1;		/* 00a: how dark it is, 0 to 10 */
	Sint8	routine_0;		/* 00c: the page shown */
	Sint8	routine_1;		/* 00d: the page's step */
	Sint8	cursor;		/* 00e: the menu's line the cursor is on */
	Sint8	cur_y;	/* 00f: the line the cursor is on in a page: the exit's yes or no, the training's settings */
	Float	win_x;		/* 010: half the window's size */
	Float	win_y;		/* 014 */
	Sint8	no_exit_flag;	/* 018: 1 while a page opened from the menu is shown, 0 back on the menu (only set) */
	Sint8	key_config;	/* 019: the button config is up: the window is its size as the pause ends; never set */
	Sint8	key_r_no;	/* 01a: and its window is open; only cleared */
	Sint8	cmd_list;		/* 01b: the side whose command list is shown */
	Sint32	cmd_r_no;	/* 01c: the command list's step; only cleared */
	Sint16	ctr[2];	/* 020: the menus' timers: [0] the cursor's blink and the pages' waits, [1] a page's wait */
	Uint8	unk_24[0x40 - 0x24];
} PAUSE_WORK;


/* the home game's options */
/* what each of a side's buttons does */
typedef struct KEY_CONF {
	Uint16	key[8];
} KEY_CONF;

typedef struct OPTION_WORK {
	Sint8	nando;		/* 000: Sys->nando0 at first */
	Sint8	timer_level;		/* 001: Sys->timer_type at first */
	Sint8	damage_level;		/* 002: Sys->damage_level at first */
	Sint8	turbo_mode;		/* 003: Sys->turbo_mode at first */
	Uint8	unk_04;
	Sint8	sound_type;		/* 005: the sound output: 1 stereo */
	Sint8	auto_save_flag;	/* 006: the memory card's auto save on */
	Sint8	purupuru;	/* 007: the vibration setting: a bit for each side whose packs may shake */
	Uint8	quick_select;		/* 008: Sys->easy_sel_flag as a game starts */
	Sint8	quick_continue;	/* 009: Sys->easy_continue as a game starts (the game options' eighth) */
	Uint8	edit_groove_flag;		/* 00a: Sys->edit_groove_flag as a game starts; the edited grooves may be chosen */
	Sint8	bgm_on;	/* 00b: the music on */
	Sint8	se_on;	/* 00c: the sounds on */
	Sint8	secret_flag;		/* 00d: opened: the grooves' edit, the mode menu's ninth mode and the option that lets edited grooves be chosen (the ending's new_open 1) */
	Uint8	unk_0e[0x10 - 0x0e];
	Float	adjust_x;	/* 010: the screen's position */
	Float	adjust_y;
	Uint8	unk_18[0x1d - 0x18];
	Uint8	adjust_flag1;	/* 01d: Sys->adjust_flag as the options are set */
	Uint8	unk_1e;
	Sint8	secret_stage;		/* 01f: the hidden stages opened, a bit each: Sys->secret_stage as a game starts (the network game's adds the other side's) */
	KEY_CONF key_conf[2];	/* 020: what each side's buttons do */
	Sint8	round_1p;	/* 040: the rounds that win a single match, less one, in the arcade mode */
	Sint8	round_2p;		/* 041: and in the versus */
	Sint8	vs_1p;		/* 042: side 1 is played by the computer in the versus */
	Sint8	vs_2p;		/* 043: and side 2 */
	Sint8	vital_mode_1p;		/* 044: side 1's Sys->life_type at first */
	Sint8	vital_mode_2p;		/* 045: and side 2's */
	Sint8	dummy_guard_1p;		/* 046: side 1's Sys->guard_type at first */
	Sint8	dummy_guard_2p;		/* 047: and side 2's */
	Sint8	gauge_mode_1p;		/* 048: side 1's Sys->super_type at first */
	Sint8	gauge_mode_2p;		/* 049: and side 2's */
	Sint8	guard_gauge_mode_1p;		/* 04a: side 1's Sys->guard_gauge_mode at first */
	Sint8	guard_gauge_mode_2p;		/* 04b: and side 2's */
	Sint8	same_char;		/* 04c: Sys->same_char as a game starts */
	Sint8	exop_pit_on;		/* 04d: Sys->pit_off_flag as a game starts */
	Uint8	side_open;		/* 04e: opened: the options' page of each side's settings (extra_option_move); on the Dreamcast the ending opens it (ending_init, new_open 8), as does CS_SecretOpen */
	Sint8	point_free;		/* 04f: opened: an edited groove may cost more than 4000 points */
	Uint8	code_open;		/* 050: opened: light and medium punch held as a side starts set its code_flag (BossModeCk; the arcade's is pass_open 3); the ending's new_open 4 */
	Uint8	option_free[0x80 - 0x51];	/* 051: spare, never used */
} OPTION_WORK;

extern OPTION_WORK option_def ;	/* the options at first */

/* an option's secret as the menus and the game see it: on the host, unlock = all opens each for the session, and
   CS_Option_Work (which the memory card keeps) is left as it was won */
#ifdef HOST_PORT
#define OPTION_OPEN( secret )	( CS_Option_Work.secret || host_unlock )
#define OPTION_STAGES	( host_unlock ? 3 : CS_Option_Work.secret_stage )
#else
#define OPTION_OPEN( secret )	( CS_Option_Work.secret )
#define OPTION_STAGES	( CS_Option_Work.secret_stage )
#endif

/* an edited groove */
typedef struct EDIT_GROOVE {
	Sint16	point;		/* 000: what it costs: 4000 at most for the network game */
	Sint8	point_free;	/* 002: CS_Option_Work.point_free as it was when last edited; 2 in the network's data while edited grooves may be used */
	Sint8	gauge;		/* 003: its gauge: C, A, P, S, N, K, 6 none */
	Sint8	block;		/* 004: 1 for each system ability it has: blocking, */
	Sint8	just;		/* 005: just defence, */
	Sint8	chain;		/* 006: chains, */
	Sint8	air_chain;	/* 007: air chains, */
	Sint8	sp_cancel;	/* 008: specials cancelled by supers, */
	Sint8	nm_cancel;	/* 009: normals cancelled by both; */
	Sint8	step;		/* 00a: and for each sub system: the step, */
	Sint8	run;		/* 00b: the run, */
	Sint8	roll;		/* 00c: the roll, */
	Sint8	dodge;		/* 00d: the dodge, */
	Sint8	gc_attack;	/* 00e: the guard cancel attack, */
	Sint8	gc_move;	/* 00f: and move, */
	Sint8	air_guard;	/* 010: the air guard, */
	Sint8	small_jump;	/* 011: the small jump, */
	Sint8	late_up;	/* 012: the late get up, */
	Sint8	down_recover;	/* 013: the down recovery */
} EDIT_GROOVE;


/* the other side's data in a network game */
typedef struct NET_DATA {
	char	msg[6][16];	/* 000: its quick messages */
	Sint8	name[PL_MAX][8];	/* 060: its characters' edited names, coded */
	Uint32	col_open[2];	/* 1e0: the characters whose extra colours it may choose, a bit each */
	Uint32	chr_open[2];	/* 1e8: and those it may choose */
	KEY_CONF key;		/* 1f0: its first side's buttons */
	EDIT_GROOVE edit_groove[2];	/* 200: its edited grooves */
	Sint8	stage_open;	/* 228: its hidden stages that may be chosen, a bit each */
} NET_DATA;


#ifdef TARGET_DC
/* the state of each port's peripheral, as pad_read last found it */
typedef struct PORT_STATE {
	Sint8	now;		/* 000: a controller is in it */
	Sint8	old;		/* 001: and the frame before */
	Sint8	six_button;	/* 002: it has the C and Z buttons */
	Uint8	unk_03;
} PORT_STATE;


/* the network game's rules */
typedef struct NET_RULE {
	Sint8	damage_level;		/* 000: Sys->damage_level, the damage's level */
	Sint8	time_speed;		/* 001: Sys->timer_level, the time speed */
	Sint8	round_time_no;		/* 002: Sys->timer_type */
	Sint8	game_speed;		/* 003: Sys->turbo_mode, the game speed */
	Sint8	gauge_mode;		/* 004: both sides' Sys->super_type */
	Sint8	same_char;		/* 005: Sys->same_char */
	Sint8	ex_col_flag;		/* 006: Sys->ex_col_flag */
	Sint8	edit_groove_flag;		/* 007: Sys->edit_groove_flag */
	Sint8	quick_msg_flag;		/* 008: Sys->quick_msg_flag */
	Sint8	member_num;		/* 009: Sys->fix_mode */
	Sint8	round_win_max;		/* 00a: Sys->round_mode */
	Sint8	groove_enable;		/* 00b: Sys->groove_enable */
	Sint8	member_ratio;		/* 00c: Sys->member_ratio */
	Uint8	unk_0d[0x10 - 0x0d];
	Sint8	game_max;		/* 010: the games of a match: 0 or above 10 one (ReBattle_Rule_Check); Sys->battle_cnt */
	Sint8	net_single;		/* 011: a single game; Sys->net_single */
	Sint8	net_no_record;		/* 012: the results are not kept; Sys->net_no_record */
	Uint8	unk_13[0x1a - 0x13];
	Sint8	unk_1a[6];	/* 01a: 0, 11, 7, 16, 28 and 40 at first */
	Uint32	char_enable[2];	/* 020: the characters that may be chosen, a bit each */
	Uint32	char_open[2];	/* 028: and those opened for both sides, whatever their cards */
} NET_RULE;

#endif

extern int Replay_status( void ) ;	/* -1 once the keys are recorded full or played back to their end */
extern void Replay_stop( void ) ;
extern void replay_net_end( void ) ;	/* the network game's recording ended */
#endif

/* a replay's head, which the replay mode's list keeps for each file on the card */
typedef struct REPLAY_HEAD {
	Uint16	year;		/* 000: when it was recorded (rtc_date_get) */
	Uint8	month, day, hour, minute, second, week;
	Uint8	battle_type;		/* 008: the match's kind (Sys->battle_type); 0x10 a network match, 0x20 a side the computer played */
	Uint8	be_flag;		/* 009: 1 a replay; in the list 0 none and 2 the place to save the last match to */
	Uint8	pl_num[2];	/* 00a: each side's members */
	Sint8	pl_type[2][3];	/* 00c: and their characters, -1 none */
	Sint8	winner;	/* 012: Sys->win_player */
	Uint8	groove;		/* 013: each side's groove, a nibble each, 6 at most */
} REPLAY_HEAD;

/* a replay: the match's settings, a line of text about it, and each side's keys as they changed */
typedef struct REPLAY_FILE {
	REPLAY_HEAD	info;	/* 000 */
	Uint8	stage_type;		/* 014: the stage; 0x80 Sys->pit_off_flag */
	Sint8	entry_flag;		/* 015: the sides people played, a bit each */
	Sint8	nando;	/* 016: the difficulty (Sys->nando1) */
	Uint8	turbo_mode;		/* 017: the game speed (Sys->turbo_mode) */
	Uint8	pl_mode[2];	/* 018: each side's groove */
	Uint8	pl_col[2][3];	/* 01a: each member's colour */
	Uint8	pl_seq[2][3];	/* 020: each side's members' order (team_order) */
	Uint8	ratio[2][3];	/* 026: each member's ratio, less one */
	Uint16	key_max_idx[2];		/* 02c: each side's keys recorded */
	Uint16	krnd;		/* 030: the random numbers as it started */
	Uint8	pal[6 * 32];	/* 032: each member's edited colours, side 1's first */
	Sint8	edit_name[6][8];	/* 0f2: and their names, coded */
	Uint8	damage_level;	/* 122: the damage's level (Sys->damage_level) */
	Uint8	train_mode[4];	/* 123: the training's settings: Sys's life_type, guard_type, super_type and guard_gauge_mode, a nibble each side */
	char	up_data[176];	/* 127: the match as text: "ULD=", its kind, its date, then each side's team, names and player */
	Uint8	pIID[8];	/* 1d7: the machine's serial (serial_get) */
	Sint8	timer_level;	/* 1df: Sys->timer_type */
	Sint8	rounds;	/* 1e0: the rounds that win a single match (Sys->round_mode) */
	Uint8	gauge;	/* 1e1: each side's edited groove, a nibble each side: its gauge, */
	Uint8	blocking;	/* 1e2: the block, */
	Uint8	just_diffence;	/* 1e3: just defence, */
	Uint8	chain_combo;	/* 1e4: chains, */
	Uint8	air_chain_combo;	/* 1e5: air chains, */
	Uint8	sp_combo_cancel;	/* 1e6: specials cancelled by supers, */
	Uint8	cancel_nml_moves;	/* 1e7: normals cancelled by both, */
	Uint8	dash;	/* 1e8: the step, */
	Uint8	run;		/* 1e9: the run, */
	Uint8	rolling;	/* 1ea: the roll, */
	Uint8	dodge;	/* 1eb: the dodge, */
	Uint8	counter_attack;	/* 1ec: the guard cancel attack, */
	Uint8	counter_movement;	/* 1ed: and move, */
	Uint8	air_guard;	/* 1ee: the air guard, */
	Uint8	small_jump;	/* 1ef: the small jump, */
	Uint8	tactical_recovery;	/* 1f0: the late get up, */
	Uint8	safe_fall;	/* 1f1: and the down recovery */
	Sint8	handicap[2];	/* 1f2: Sys->handicap, each side's handicap, 8 for none */
	Uint8	patch_buff[0x200];	/* 1f4: the patches the game used (patch_data), played back with it */
	Uint8	free[0x412 - 0x3f4];	/* 3f4: spare, never used */
	Uint16	key[2][0xd59];	/* 412: each side's keys: the keys and frames held (16 and the frames in the next word past 15) */
	Uint8	sum_data0;	/* 3976: the card file's two sums, each followed by its complement (VMS_RD_FILE's), read in with it */
	Uint8	neg_data0;	/* 3977 */
	Uint8	sum_data1;	/* 3978 */
	Uint8	neg_data1;	/* 3979 */
	Uint8	unk_397a[0x397c - 0x397a];
	Uint32	crc_align;	/* 397c: after the sums (VMS_RD_FILE's); cleared as the recording starts */
} REPLAY_FILE;

#ifdef TARGET_DC
/* a file on the disc */
typedef struct FILE_DATA {
	Uint32	size;		/* 000 */
	char	name[16];	/* 004 */
} FILE_DATA;
#else
/* a file in the ROM */
typedef struct FILE_DATA {
	Uint32	adrs;		/* 000: its offset in the ROM */
	Uint32	size;		/* 004 */
} FILE_DATA;
#endif

#ifdef TARGET_DC
/* the queue of files read from the disc in the background (load_main) */
typedef struct LOAD_CTRL {
	Sint16	get;		/* 000: the request being read */
	Sint16	put;		/* 002: where the next one goes */
	Sint8	step;		/* 004: 0 to start a file, 1 while it is read, 2 after an error */
	Sint8	flag;		/* 005: set while requests wait */
	Sint8	stat;		/* 006: the file's state as last asked (ADXF_GetStat) */
	Uint8	retry;		/* 007: the errors since a file was last read */
	Uint8	unk_08[8];
} LOAD_CTRL;
#else
/* the queue of files read a little each frame, in the frame's spare time (load_main) */
typedef struct LOAD_CTRL {
	Sint16	get;		/* 000: the request being read */
	Sint16	put;		/* 002: where the next one goes */
	Sint8	step;		/* 004: 0 to start a file, 1 while it is read */
	Sint8	flag;		/* 005: set while requests wait */
	Sint32	done;		/* 008: the bytes of the file read so far */
	Sint16	rom_speed;	/* 00c: the time 0x1000 bytes take to read from the ROM */
	Sint16	ram_speed;	/* 00e: and 0x2000 bytes to copy in memory */
} LOAD_CTRL;
#endif

#define LOAD_ROM	0x8000	/* in a request's no: read the file from the ROM even if it is kept in memory */
typedef struct LOAD_REQ {
	Sint32	no;		/* 000: the file, and LOAD_ROM */
	Uint8	*adrs;		/* 004: where it goes */
	Uint8	unk_08[8];
} LOAD_REQ;

/* system.c */
#ifdef TARGET_DC
extern void system_init( void ) ;
#else
extern void system_init( int test ) ;
#endif
extern void CS_key_repeat( SW_WORK *kw ) ;
extern Sint32 VBlankInIrq( void ) ;
extern int test_sw_ck( void ) ;
extern void test_mode_jump( void ) ;
extern void book_clear_ck( void ) ;
extern void book_count_clear( void ) ;
extern void book_play_add( void ) ;
extern void book_coin_ck( void ) ;
extern void sys_set_get( SYS_SET *set ) ;
extern void sys_set_save( void ) ;
extern int sys_set_load( void ) ;
extern void warning_disp( void ) ;
extern void jamma_err_init( void ) ;
extern void jamma_err_ck( void ) ;
extern Sint8 credit_enough_ck( int side, int cont ) ;
extern void credit_str_set( void ) ;
extern void play_time_ck( void ) ;
extern Sint8 conf_pass_lv_get( Sint8 no ) ;
extern void sys_data_load( void ) ;
#if defined( HOST_PORT ) && defined( TARGET_DC )
extern FILE_DATA stream_tbl[] ;	/* every file on the disc, by number: the host's English patch renames some */
#else
extern const FILE_DATA stream_tbl[] ;	/* every file in the ROM, by number */
#endif
/* the files, by their names on the Dreamcast's disc (stream_tbl); the arcade's first fifteen are the same */
#define FILE_AICADRV	0x000	/* the sound driver */
#define FILE_FONT		0x001	/* the system's font */
#define FILE_DEBUG		0x003	/* the system's sprites */
#define FILE_S20RM04	0x004	/* the font's letters */
#define FILE_MESJ_WIN	0x005	/* the win messages, in Japanese */
#define FILE_MESJ_DM	0x006	/* the scenes' texts */
#define FILE_MESE_WIN	0x007	/* and in English */
#define FILE_MESE_DM	0x008
#define FILE_DM00FAC	0x00d	/* the large faces */
#define FILE_DM01FAC	0x00e	/* and the small */
#define FILE_DM40POL	0x197
#define FILE_DM04TEX	0x199
#define FILE_DM05POL	0x19a	/* the common models */
#define FILE_DM05TEX	0x19b
#define FILE_DM07POL	0x1a0	/* the fade's */
#define FILE_DM07TEX	0x1a1
#define FILE_DM18POL	0x1b6	/* the join's */
#define FILE_DM18TEX	0x1b7
#define FILE_ASK		0x205
extern Uint32 file_load( Sint32 no, void *adrs, Sint32 a ) ;
extern void LoadBinReq( Uint32 no, void *adrs ) ;
extern Sint32 LoadBusyCheck( void ) ;
extern int LoadBusyCheckOnce( Uint32 no ) ;
extern void load_init( void ) ;
extern void load_main( void ) ;

/* the frame's other system modules */
extern void CS_System_Init( void ) ;
extern void System_Init( void ) ;	/* Sys cleared and started */
extern void CS_ConfigSet( void ) ;	/* the settings copied into Sys */
extern void vib_init( void ) ;
extern void Vib_req( int plid, int kind ) ;	/* vibration kind for side plid */
extern void Vib_stop( void ) ;
extern void vib_move( void ) ;
extern void tex_req_send( void ) ;	/* the texture asked for sent, each vertical blank */
extern void sys_dummy( void ) ;	/* does nothing */
#ifdef TARGET_DC
extern void stage_file_load( void ) ;	/* the stage's file, by pic_no */
extern void option_init( void ) ;	/* the home options' defaults, and the console's sound mode */
extern void CS_TrainInit( void ) ;	/* the training settings from their defaults */
extern void CS_Network_init( void ) ;	/* the save data's buffers set, and the settings from them */
extern void nwInit_WorkReset( void ) ;	/* the home game's work cleared */
#endif
extern void System_Main( void ) ;
extern void task_init( void ) ;	/* the system tasks: the start, the attract and the game */
extern void MainDemo( void ) ;
extern void MainGame( void ) ;
extern void RndInit( void ) ;
extern void softdip_init( void ) ;
extern void Rank_work_init( void ) ;	/* the ranking from its defaults */
extern void Work_init_all_all( void ) ;	/* every work and both fighters cleared */
extern void Player_work_init_sys( int id ) ;	/* a fighter cleared */
extern void Player_work_init( int id ) ;	/* a fighter cleared but for its side's entry (from pl_r_no_0) */
extern void CS_GameConfigSet( void ) ;	/* the match's settings as a game starts: the teams' sizes by its kind */

/* a point of a table read by motion_float_liner and tbl_step_get: its value, and the key it starts at */
typedef struct TBL_POINT {
	Sint16	val ;
	Sint16	key ;
} TBL_POINT ;
extern Float motion_float_liner( TBL_POINT *tbl, int x, int n ) ;	/* the value at key x, along the line between two points */
extern Sint16 tbl_step_get( TBL_POINT *tbl, int x, int n ) ;	/* the last point's at or before x */
extern void col_send( void ) ;	/* ColorRam's changed lines sent */
extern void font_tex_send( void ) ;	/* the font's new characters sent */
extern void screen_move( void ) ;
extern void GameTransReset( void ) ;
extern void GameTrans( void ) ;
extern void GameTransSet( void ( *func )( void ) ) ;	/* func draws this frame */
extern void GTrPrint( Sint16 cx, Sint16 cy, Sint32 pal, const char *fmt, ... ) ;	/* a line of text this frame */
extern void SysTransReset2( void ) ;
extern void SysTransSet( void ( *func )( void ) ) ;	/* the same, on the second queue */
extern void STrPrint2( Sint16 x, Sint16 y, Sint32 col, const char *fmt, ... ) ;
extern void SysTrans2( void ) ;
extern void Palette_Init( void ) ;
extern void Texture_Init( void ) ;
extern Sint32 vblank_func( void ) ;
extern void vsync_wait( void ) ;
extern Uint32 file_load_reloc( Sint32 no, void *adrs ) ;	/* a file whose table of 16-byte entries is moved to adrs */
extern void obj_file_reloc( void *data, Uint8 *adrs ) ;	/* a file of models, its pointers moved to where it and its textures are */
extern void com_data_init( void ) ;	/* the work at 0x0cdfe000, and file 4 */
extern void vms_init( void ) ;
extern void Work_init_all( void ) ;	/* every work list emptied */
extern void Work_move( Uint8 chain_no ) ;	/* each work of a list moved */
extern int no2code( Sint8 *code, char *str ) ;	/* a coded name written out; its length less the spaces at its end */
extern int no2code2( Sint8 *code, char *str ) ;	/* the same, each code a letter */
extern void scene_file_load( int no ) ;	/* the files of a scene, read now */
extern void scene_file_req( int no ) ;	/* the files of a scene, asked for */
extern void scene_load( int no ) ;	/* the data of a scene, by number */
#ifdef TARGET_DC
extern Sint16 scene0_file_tbl[22] ;	/* scene 0's two files, by stage_type */
extern Sint32 scene_ofs_tbl[136] ;	/* where each scene's two files go, from SCENE_BUFF */
extern Sint16 scene_file_tbl[136] ;	/* each scene's two files */
#else
extern Sint16 scene0_file_jpn[22] ;	/* scene 0's two files, by stage_type: in Japan, and elsewhere */
extern Sint16 scene0_file_etc[22] ;
extern Sint32 scene_ofs_tbl[72] ;	/* where each scene's two files go, from SCENE_BUFF */
extern Sint16 scene_file_jpn[72] ;	/* each scene's two files: in Japan, and elsewhere */
extern Sint16 scene_file_etc[72] ;
#endif

/* a side's vibration: its frames left (-1 to start it) and its kind in vib_tbl */
typedef struct VIB_WORK {
	Sint32	vib_timer ;
	Sint32	vib_kind ;
} VIB_WORK ;

typedef struct SCENE_HEAD {
	void	**obj ;	/* 000: the scene's models */
	Sint32	cnt ;	/* 004: how many */
	struct NLthd *thd ;	/* 008: their textures, ended by one of width 0 */
} SCENE_HEAD ;
extern void op_sound_load( void ) ;	/* the opening's sound pack */
extern void fog_move( void ) ;	/* does nothing */

/* the board's clock, and the timer in microseconds (tmr_micro_get) */
typedef struct RTC_TIME {
	Uint32	sec;		/* 000: the clock's seconds */
	Uint32	usec;		/* 004: and the microseconds since the clock last changed */
} RTC_TIME;

extern Uint32 tmr_micro_get( void ) ;
extern int rtc_time_get( RTC_TIME *tm ) ;

/* the attract's messages */
/* the game's scenes */
extern void PlOverMove( void ) ;
extern void sw_set( void ) ;	/* each side's switches copied for its fighter */
extern void SelectMainMove( void ) ;	/* the game's scenes: the select, the fight, the continue, the game over and the ending */
extern void GameMainMove( void ) ;
extern void ContinueMainMove( void ) ;
extern void continue_fade( void ) ;	/* the continue's and the game over's dark plane behind */
extern void GameoverMainMove( void ) ;
extern void EndingMainMove( void ) ;
extern const Sint8 com_team_tbl[] ;	/* the teams the computer's start from, 15 for each of 8 */
/* the scenes, scene_file_set's, scene_file_req's and scene_load's numbers, with their two files on the
   Dreamcast's disc (xxxxPOL and xxxxTEX); the arcade's 0 to 35 are the same scenes */
#define SCENE_STAGE			0	/* the stage's, by stage_type */
#define SCENE_FIGHT_1		1	/* DM04, the fight's */
#define SCENE_EFFECT		2	/* EFCT */
#define SCENE_SEL_GROOVE	3	/* DM00, the select's grooves */
#define SCENE_SEL_GRID		4	/* DM01, its grid */
#define SCENE_SEL_ORDER		5	/* DM02, its order */
#define SCENE_VS			6	/* DM03 */
#define SCENE_COMMON		7	/* DM05, under most scenes */
#define SCENE_RESULT_1		8	/* DM06, the win message's, the continue's and the game over's */
#define SCENE_FADE			9	/* DM07 */
#define SCENE_RANKING		10	/* DM08 */
#define SCENE_FIGHT_2		11	/* DM09 */
#define SCENE_OPENING_1		12	/* DM10 to DM15, the opening's, the last also the title's */
#define SCENE_OPENING_2		13
#define SCENE_OPENING_3		14
#define SCENE_OPENING_4		15
#define SCENE_OPENING_5		16
#define SCENE_OPENING_6		17	/* 18 has its files too, unused */
#define SCENE_PICT			19	/* DM16; 20 (DM17) unused */
#define SCENE_JOIN			21	/* DM18 */
#define SCENE_RESULT_2		22	/* DM19, with SCENE_RESULT_1 */
#define SCENE_END_TALK		23	/* DM20 */
#define SCENE_END_NA		24	/* DM21 */
#define SCENE_TALK_2		25	/* DM22 to DM25 */
#define SCENE_TALK_3		26
#define SCENE_TALK_4		27
#define SCENE_TALK_5		28
#define SCENE_STAFF_1		29	/* DM26 to DM28 */
#define SCENE_STAFF_2		30
#define SCENE_STAFF_3		31
#define SCENE_CREDIT		32	/* DM29 */
#define SCENE_TALK			33	/* DM30 */
#define SCENE_RANKING_2		34	/* DM10, SCENE_OPENING_1's files */
#define SCENE_TITLE_SPR		35	/* SPR_TTL, a file only */
#define SCENE_OPT_GAME		36	/* DC00 to DC15, the Dreamcast's own */
#define SCENE_OPT_KEY		37
#define SCENE_OPT_ADJ		38
#define SCENE_OPT_SND		39
#define SCENE_OPT_CARD		40
#define SCENE_OPT_SEL		41	/* the options' menu of pages */
#define SCENE_CARD			42	/* the memory card's, under the other menus */
#define SCENE_OPT_SIDE		43
#define SCENE_OPT_RANK		44
#define SCENE_COL_EDIT		45
#define SCENE_HOME_MENU		46
#define SCENE_REPLAY_MENU	47
#define SCENE_DC_SELECT		48
#define SCENE_SURVIVAL		49
#define SCENE_GROOVE_EDIT	50
#define SCENE_PLAY_END		51	/* 52 (DC16) and 53 to 55 (DC10's again) unused */
#define SCENE_NET_1			56	/* DC20, net_char_load's 0 */
#define SCENE_NET_2			57	/* DC21, its 1 */
#define SCENE_NET_RESULT	58	/* DC22, its 2 and 3: the results and the modem */
#define SCENE_NET_HOME		59	/* DC23, its 5: the home game's network menu; 60 (DC24) unused */
#define SCENE_NET_COMMON	61	/* DC25, with SCENE_NET_1 and SCENE_NET_2 */
#define SCENE_NET_HELP		62	/* DC26, its 4 */
#define SCENE_ADX_LOGO		64	/* SPR_ADX, a file only; 63 (SPR_ACC) and 67 (SPR_PAL) unused */
#define SCENE_TRAINING		65	/* SPR_TRN */
#define SCENE_LOGO			66	/* SPR_FSH */
extern void scene_file_set( int no ) ;	/* a scene's files read, and its data set */
extern void country_file_load( void ) ;	/* file 5 in Japan, 7 elsewhere */
extern void country_file_req( void ) ;
extern void country_file2_load( void ) ;	/* 6, or 8 */
extern void country_file2_req( void ) ;
extern void net_msg_init( void ) ;	/* the network fight's quick messages: none showing */
extern void SerifuMove( void ) ;	/* each side's asked for */
extern void net_msg_disp( void ) ;	/* and shown */
extern void ask_file_load( void ) ;	/* the network's question file, on the Dreamcast */
extern void gauge_frame_set( void ) ;	/* the fight's frame of the gauges */
extern void Pit02_set( void ) ;	/* the fight's score, time and marks */
extern Sint16 round_timer_calc( void ) ;	/* the round's time's tenths of a second */
extern void round_work_init( void ) ;	/* the fight's work cleared */
extern void nando_init( void ) ;	/* the computer's level of play, by the difficulty */
extern void PlDemoMove( void ) ;	/* a frame of the fight */
extern void Ranking_demo( void ) ;	/* the attract's ranking */
extern void play_demo_work_set( void ) ;	/* the stage and both fighters at random */

extern void copyright_disp( void ) ;
extern void attract_disp( void ) ;
extern void demo_insert_disp( void ) ;
extern void demo_credit_disp( void ) ;

/* cache.src: the operand cache over a range dropped (cache_inv) or written back (cache_purge) */
extern void cache_inv( void *adrs, Uint32 size ) ;
extern void cache_purge( void *adrs, Uint32 size ) ;

/* the sound */
extern void sound_init( void ) ;	/* the sound driver and its data, from file 0 */
extern void sound_vsync( void ) ;
extern void sdStreamStopN( void ) ;
extern void sound_all_off( void ) ;
extern void se_all_off( void ) ;
extern void pl_sound_load( void ) ;	/* the fighters' sound packs */
extern void stg_sound_load( void ) ;	/* the stage's */
extern void ex_sound_load2( void ) ;	/* the continue's pack in place of the players' */
extern void scene_sound_load( Sint8 no ) ;	/* a scene's sound pack */
extern void sdStreamFadeOutN( Uint16 timer ) ;	/* the music faded out over timer frames */
extern void sound_req( Uint32 code, Uint32 no, int pan, int side ) ;	/* sound no of a pack on a port */
extern void song_req( Uint8 no ) ;
extern void se_vol_req( int code, Uint32 no, Uint8 vol ) ;	/* a sound's volume */
extern void se_pan_req( Uint32 code, Uint32 no, int pan, int side ) ;	/* a sound moved to pan */
#ifdef TARGET_DC
extern void sound_all_off( void ) ;
extern void port_sound_off( Uint8 port ) ;
extern void stg_se_off( void ) ;
extern void stream_pause( Uint8 flag ) ;
#endif

/* a sound of a pack, a row of eight bytes: its sequence, its channel's volume and pan, and the
   next sound with it */
typedef Uint8 SE_DATA[8] ;
#define SE_CMD	1	/* the request's command */
#define SE_NO	2	/* the sequence */
#define SE_BANK	3
#define SE_CH	4	/* its MIDI channel */
#define SE_VOL	5	/* its volume, 0xff the pack's */
#define SE_PAN	6	/* its pan, 0xfe the one asked for, 0xff none */
#define SE_NEXT	7	/* the sound played with it, 0xff none */

/* se_tbl.c: the packs' sounds */
extern SE_DATA sys_se_tbl[] ;	/* the common pack's */
extern SE_DATA *pl_se_tbl[PL_MAX] ;	/* each character's */
extern SE_DATA *scene_se_tbl[] ;	/* each stage's, then the scenes' */

/* the songs, bgm_req's and bgm_load's numbers, named by their streams on the Dreamcast's disc (ADX_xxxx) */
#define BGM_ST08	8	/* 0 to 11 the stages' (ST00 to ST0B), by stage_type */
#define BGM_ST09	9
#define BGM_ST0A	10
#define BGM_ST0B	11
#define BGM_OPEN	12
#define BGM_GRV		13	/* the groove select */
#define BGM_SEL1	14	/* the character select, one or the other */
#define BGM_SEL2	15
#define BGM_RATO	16	/* the ratios */
#define BGM_VS		17
#define BGM_WIN1	18	/* the winner's, one of three */
#define BGM_WIN4	21
#define BGM_CONT	22
#define BGM_NAME	23	/* the name entry */
#define BGM_OVER	24
#define BGM_RANK	25
#define BGM_HER1	26	/* a new challenger */
#define BGM_HER2	27
#define BGM_NOIS	28
#define BGM_MENU	29	/* the Dreamcast's menus */
#define BGM_FNAL	30
#define BGM_DM01	31
#define BGM_DM02	32
#define BGM_NEWS	33
#define BGM_END1	34
#define BGM_END2	35
#define BGM_ROLL	36
#define BGM_WIN5	37

/* se_req.c: the music, the stage's, the menus' and the narrator's sounds */
extern void bgm_stop( void ) ;	/* the music stopped (in the second version) */
extern void bgm_prepare( void ) ;	/* the Dreamcast's sounds stopped and its music paused while a scene loads */
#ifdef TARGET_DC
extern void bgm_start( void ) ;	/* and started */
extern void bgm_start_dummy( void ) ;
extern void bgm_load( Uint8 no ) ;	/* song no, when the music is on */
#else
extern void bgm_req( Uint8 no ) ;	/* song no */
#endif
extern void bgm_dummy( void ) ;
extern void CpSnd_st_vo_Req( Uint8 no ) ;	/* the stage's sound no, from the middle */
extern void CpSnd_cm_sd_Req( Uint8 code, Sint32 pos ) ;	/* a sound of the common pack, for the menus */
#ifdef CVS2_REV2
extern void CpSnd_cm_sd_Req2( Uint8 no, Sint32 pan ) ;	/* the same, with the sounds off */
#endif
extern void CpSnd_na_vo_Req( Uint8 code, Sint32 pos ) ;	/* a sound effect of the common pack */
extern void CpSnd_sl_vo_Req( Uint8 no, Sint32 pan, Sint32 unused ) ;	/* a narrator's line */
extern void CpSnd_sl_vol_Req( Uint8 no, Uint8 vol ) ;	/* its volume */
extern void CreditSd( int type ) ;	/* the coin's sound, and the narrator's line for the first */

#endif
