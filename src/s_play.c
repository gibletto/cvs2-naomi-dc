/* The game's fight scene: the versus screen, each round's set-up, its fight, its finish and bonuses,
   the next round or match, the talks before and after, and the frame of the fight. */
#include "system.h"
#include "work.h"
#include "scr.h"
#include "player.h"
#include "vs.h"
#include "select.h"
#include "call.h"
#include "font.h"
#ifdef TARGET_DC
#include "dc.h"
#endif

extern Sint32 Dm20_set( void ) ;
extern Sint32 Dm20_01_set( void ) ;
extern Sint32 Dm22_set( void ) ;
extern Sint32 Dm23_set( void ) ;
extern Sint32 Dm24_set( void ) ;
extern Sint32 Dm25_set( void ) ;
extern void plt_init( void ) ;
extern void plt_move( void ) ;
extern void sound_unlock( void ) ;
extern int akebono_move( void ) ;
extern void akebono_pull( void ) ;
#ifdef HOST_PORT
extern void inputs_move( void ) ;	/* the input history's (disp.c) */
extern void framedata_move( void ) ;	/* the frame data readout's count (disp.c) */
#endif
extern void game_disp( void ) ;	/* the fight drawn */
#ifdef TARGET_DC
extern int sprintf( char *s, const char *format, ... ) ;
extern Sint32 rebattle_check( void ) ;	/* the network game's continue: 1 back to the title, 3 still choosing, 4 its end */
extern Uint8 COM_R_No_5 ;
extern Uint8 net_no_outside ;	/* the outside line's number is not dialled */
extern Sint8 USER_PL_ID ;	/* in a network game, the side that is this console's */
extern void TrainingWorkSet( void ) ;	/* the training's settings put in place */
extern void CS_PauseInit( void ) ;	/* which sides may pause, by the mode */
extern void CS_PauseCheck( void ) ;	/* a side's start button, or its pad pulled out, holds the fight */
extern void CS_PauseMove( void ) ;	/* the pause's menus, each frame the fight is held */
extern void Replay_record_net( void ) ;	/* the network match's keys recorded for its replay */
extern void Replay_play_main( void ) ;	/* each side's keys played back */
extern void Replay_record_continue( void ) ;	/* a fight's replay recorded */
extern void Replay_play_continue( void ) ;	/* and played */
extern Sint32 ReBattle_Rule_Check( void ) ;	/* 1 while the network match has games to come */
extern void Replay_record_pause( void ) ;	/* the replay's recording ended */
extern void Replay_play_pause( void ) ;	/* and its playing */
extern void patch_version_disp( void ) ;	/* the version, at the top right */
extern void Replay_record( void ) ;	/* the replay's recording started */
extern void replay_play_init( void ) ;	/* and its playing */
extern void SurvivalDemoMain( void ) ;	/* survival's next match */
extern int Replay_demo_cut( void ) ;	/* Start or a button on a side that may pause */
extern void suv_stage_set( PLAYER_WORK *pl ) ;	/* survival's next fighter */
extern void SurvivalClearDemo( void ) ;	/* survival's end */
extern void VersusResult( void ) ;	/* play_end.c: the versus mode's results, after a match */
extern void ReplayResult( void ) ;	/* and a replay's end */
extern Uint8 rp_from_end ;	/* the replay mode's list came from a replay's end, and goes back to it */
#endif
#ifdef CVS2_REV2
extern int stream_err_ck( void ) ;	/* 1 when the song's stream has failed */
#endif
extern const Uint8 stage_tbl[] ;	/* the stage of each of the five matches, by route, five to a row */
extern void *memcpy( void *s1, const void *s2, unsigned long n ) ;

/* the versus screen's order of the members, a side's, kept in its computer's work */
typedef struct {
	Sint8	step ;		/* 494 */
	Sint8	timer ;		/* 495: the frames before the next pick */
	Sint8	member[4] ;	/* 496: the members not yet picked, -1 once picked */
	Sint8	order[4] ;	/* 49a: the members in the order picked */
	Sint8	cnt ;		/* 49e: the members picked */
	Sint8	num ;		/* 49f: the team's members */
	Sint16	timer2 ;	/* 4a0: the frames left to pick */
} ORDER_WORK ;

#define ORDER_WK( w )	( ( ORDER_WORK * )&( w )->em_r_no_0 )

static void stage_init( void ) ;
static void start_demo( void ) ;
static void game_body( void ) ;
static void clear_demo( void ) ;
static void boss_demo( void ) ;
static void replay_save( void ) ;
static void net_wait( void ) ;
static void rival_demo( void ) ;
static void replay_resave( void ) ;
static void body_load( void ) ;
static void body_init( void ) ;
static void body_sync( void ) ;
static void body_round( void ) ;
static void body_main( void ) ;
static void body_wait( void ) ;
static void body_score( void ) ;
static void body_exit( void ) ;
static int body_score_sub( void ) ;
static void round_timer_set( void ) ;
static void round_timer_type_set( void ) ;
static void game_move_sub( void ) ;
static void game_sort_sub( void ) ;
static void game_round_end_ck( void ) ;
static void game_round_next( void ) ;
static void next_demo_ck( void ) ;
static void pl_hp_recover( void ) ;
static Sint16 recover_hp_calc( void ) ;
#ifdef TARGET_DC
static Sint16 recover_hp_calc_s( PLAYER_WORK *pl ) ;
#endif
static void stage_clr_check( PLAYER_WORK *w, PLAYER_WORK *em ) ;
static void round_win_cnt_up( PLAYER_WORK *w ) ;
static void complete_check( PLAYER_WORK *w ) ;
void ToSelect( void ) ;
void turbo_init( void ) ;
static void turbo_check( void ) ;
#ifdef CVS2_REV2
int player_face_type_check( int side, int groove ) ;
#else
int player_face_type_check( int groove ) ;
#endif
#ifdef CVS2_REV2
static void easy_boss_sel( void ) ;
#endif
static void oder_select( void ) ;
static void oder_sel_sub( PLAYER_WORK *w ) ;
static Sint8 oder_shot_ck( PLAYER_WORK *w ) ;
Sint8 Pl_color_set( int side, int no ) ;
static Uint8 pl_color_ck( int side, int no, int chr, int col ) ;
static void ending_set( void ) ;
#ifdef TARGET_DC
static void suv_disp_timer( void ) ;
#endif
static void edit_player_set( PLAYER_WORK *pl_w ) ;
#ifdef TARGET_DC
static void pl_gauge_recover( int side ) ;
static void training_check( void ) ;
#endif
void next_stage_set( PLAYER_WORK *pl ) ;
extern void HereDemoMain( void ) ;	/* sel_join.c: a side joining the fight */
extern void CpuHereCheck( PLAYER_WORK *pl ) ;	/* win_mes.c: the bosses */
extern void boss_select_set( Sint8 no ) ;
extern void BossBattleCheck( void ) ;
extern void BossBattleSet( PLAYER_WORK *pl ) ;
extern void win_main( void ) ;
#ifdef CVS2_REV2
void ToFileSelect2( void ) ;
#endif

/* the frames of the clock's count, by the time speed setting */
static Sint16 round_timer_tbl[4] = { 79, 59, 49, 39 } ;
#ifdef CVS2_REV2
/* the same counted from 1, unused */
static Sint16 time_speed_tbl2[4] = { 80, 60, 50, 40 } ;
#endif
/* the round's time, by its setting; 3 has none */
#ifdef CVS2_REV2
static Sint16 round_time_tbl[4] = { 30, 60, 99, 99 } ;
#else
static Sint16 round_time_tbl[4] = { 29, 59, 99, 99 } ;
#endif

/****************************************************************/
/*			The fight scene, run each frame						*/
/****************************************************************/
void GameMainMove( void )
{
	static void ( *game_main_jmp[] )( void ) = {
		stage_init, start_demo, game_body, clear_demo, boss_demo,
		replay_save, net_wait, rival_demo, replay_resave,
	} ;

	if( Sys->sanka_flag ) HereDemoMain() ;
	game_main_jmp[Sys->r_no_3]() ;
	if( Sys->sanka_flag ){
		Work_move( 8 ) ;
		GameTransSet( scene_disp_f ) ;
	}
}

/* the talk before a fight */
static void rival_demo( void )
{
	if( Dm20_set() ) Sys->r_no_3 = 1 ;
}

/*==============================================================*/
/*			A match's start: the steps and flags cleared, the	*/
/*			game's speed, and each side's score kept			*/
/*==============================================================*/
static void stage_init( void )
{
	int side ;

	Sys->r_no_3 ++ ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
#ifdef TARGET_DC
	Replay_stop() ;
#endif
	Sys->no_attend_flag = 1 ;
	Sys->entry_buff = Sys->entry_flag ;
	Sys->stage_clr_flag = 0 ;
	Sys->vs_flag = 0 ;
	Sys->round = 0 ;
	Sys->final_round_flag = 0 ;
	if( Sys->boss_mode_flag ) Sys->nando1 = Sys->nando0 ;
	Sys->boss_mode_flag = 0 ;
#ifdef CVS2_REV2
	Sys->boss_set_flag = 0 ;
#endif
	Sys->turbo_speed = 0 ;
	if( Sys->turbo_mode == 1 ) Sys->turbo_speed = 3 ;
	if( Sys->turbo_mode == 2 ) Sys->turbo_speed = 5 ;
	if( Sys->turbo_mode == 3 ) Sys->turbo_speed = 6 ;
	if( Sys->turbo_mode == 4 ) Sys->turbo_speed = 7 ;
	Sys->win_player = -1 ;
	round_work_init() ;
	player_work[0].pl_enemy_flag = 1 ;
	player_work[1].pl_enemy_flag = 1 ;
	player_work[0].recover_damage = 0 ;
	player_work[1].recover_damage = 0 ;
	if( Sys->entry_flag == 3 || Sys->event_flag ){
		Sys->vs_flag = 1 ;
#ifdef TARGET_DC
	} else if( !Sys->cs_mode_flag ){
#else
	} else {
#endif
		side = Sys->entry_flag == 1 ? 0 : 1 ;
		Sys->stage = player_work[side].my_stage_num ;
		if( Sys->talk_req & 1 ){
			Sys->r_no_3 = 7 ;
			Sys->talk_req &= ~1 ;
		}
		if( player_work[side].code_flag ) Sys->boss_mode_flag = 1 ;
#ifdef TARGET_DC
	} else {
		side = Sys->entry_flag == 1 ? 0 : 1 ;
		Sys->stage = player_work[side].my_stage_num ;
#endif
	}
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_VERSUS ){
		Sys->vs_flag = 1 ;
		Sys->entry_flag = Sys->player_flag ;
	}
	if( Sys->cs_mode_flag == HOME_TRAINING ){
		Sys->vs_flag = 1 ;
		if( CS_Train_Work.dummy[2] != 3 ){
			player_work[0].pl_enemy_flag = 0 ;
			player_work[1].pl_enemy_flag = 0 ;
		} else Sys->entry_flag = Sys->player_flag ;
	}
#endif
	if( Sys->entry_flag & 1 ) player_work[0].pl_enemy_flag = 0 ;
	if( Sys->entry_flag & 2 ) player_work[1].pl_enemy_flag = 0 ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_VERSUS ){
		if( CS_Option_Work.vs_1p ) player_work[0].pl_enemy_flag = 1 ;
		if( CS_Option_Work.vs_2p ) player_work[1].pl_enemy_flag = 1 ;
	}
	if( !( side = Sys->cs_mode_flag ) || side == HOME_VERSUS ){
		if( Sys->battle_type == BATTLE_SINGLE ){
			if( !Sys->vs_flag ) Sys->round_mode = CS_Option_Work.round_1p + 1 ;
			else Sys->round_mode = CS_Option_Work.round_2p + 1 ;
		}
	}
#endif
	if( ( player_work[0].cont_gp_point = player_work[0].gp_point - 50000 ) < -999999 ) player_work[0].cont_gp_point = -999999 ;
	if( ( player_work[1].cont_gp_point = player_work[1].gp_point - 50000 ) < -999999 ) player_work[1].cont_gp_point = -999999 ;
	player_work[0].score = 0 ;
	player_work[1].score = 0 ;
	stage_nando() ;
	bg_set( 0 ) ;
	em_init_yu() ;
	if( Sys->boss_mode_flag ){
		Sys->nando1 = 7 ;
		nando_init() ;
	}
}

/*==============================================================*/
/*			The versus screen: the fade in, the screen shown	*/
/*			until a key, its sounds, and the fade out			*/
/*==============================================================*/
static void start_demo( void )
{
	PLAYER_WORK *pl_w ;

#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_SURVIVAL ){
		SurvivalDemoMain() ;
		return ;
	}
#endif
	if( Sys->here_busy_flag && Sys->r_no_4 ) return ;
	switch( Sys->r_no_4 ){
	case 0 :
		if( LoadBusyCheck() ) return ;
		Palette_Init() ;
		Texture_Init() ;
		if( Sys->entry_flag == 3 ) screen_fade_set( -1, 16, SCREEN_WIPE_IN_A ) ;
		else if( !Sys->boss_demo_flag ) screen_fade_set( -1, 16, SCREEN_WIPE_IN_A ) ;
		else if( Sys->boss_talk_no < 2 ) screen_fade_set( 0xffff0000, 16, SCREEN_FADE_IN ) ;
		else screen_fade_set( 0xff000000, 16, SCREEN_FADE_IN ) ;
		Work_init_all() ;
		camera_init( 0 ) ;
		bg_set( 0 ) ;
		light_set( 0 ) ;
		fog_init( 0 ) ;
		stg_sound_load() ;
		if( Sys->back_load_flag ) scene_load( SCENE_VS ) ;
		else scene_file_set( SCENE_VS ) ;
		scene_load( SCENE_COMMON ) ;
		Sys->r_no_4 ++ ;
		Dm03_set() ;
		Sys->r_no_5 = 0 ;
		Sys->r_no_6 = 0 ;
		Sys->r_no_7 = 0 ;
		Sys->cnt_3 = 0 ;
		Sys->cnt_4 = 0 ;
		Sys->cnt_5 = 0 ;
		Sys->cnt_6 = 0 ;
		Sys->cnt_7 = 0 ;
		Sys->no_attend_flag = 0 ;
		CpSnd_na_vo_Req( 123, 8 ) ;
#ifdef TARGET_DC
		if( Sys->entry_flag == 3 || Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_REPLAY || Sys->cs_mode_flag == HOME_NETWORK ){
			bgm_load( BGM_VS ) ;
		} else if( !Sys->boss_demo_flag ){
			pl_w = Sys->entry_flag == 1 ? &player_work[0] : &player_work[1] ;
			if( pl_w->my_stage_num < 5 ) bgm_load( BGM_VS ) ;
			else bgm_load( BGM_DM01 ) ;
		} else {
			if( !Sys->bgm_noreq_flag ) bgm_load( BGM_DM01 ) ;
			Sys->boss_demo_flag = 0 ;
		}
		if( Sys->cs_mode_flag == HOME_NETWORK ) com_load_set( 0 ) ;
#else
		if( Sys->entry_flag == 3 ){
			bgm_req( BGM_VS ) ;
		} else if( !Sys->boss_demo_flag ){
			pl_w = Sys->entry_flag == 1 ? &player_work[0] : &player_work[1] ;
			if( pl_w->my_stage_num < 5 ) bgm_req( BGM_VS ) ;
			else bgm_req( BGM_DM01 ) ;
		} else {
			if( !Sys->bgm_noreq_flag ) bgm_req( BGM_DM01 ) ;
#ifdef CVS2_REV2
			Sys->boss_demo_flag = 0 ;
#endif
		}
#endif
		break ;
	case 1 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_NETWORK ){
			switch( match_IO_read() ){
			case 1 :
				match_IO_get() ;
				break ;
			case 0 :
				GameTransSet( scene_disp_e ) ;
				return ;
			case -1 :
				ret_lobby_init( 0 ) ;
				return ;
			}
		}
#endif
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_REPLAY ){
			if( Replay_demo_cut() ){
				Sys->cnt_3 = 173 ;
				break ;
			}
		} else if( Game_demo_cut() ){
			Sys->cnt_3 = 173 ;
			break ;
		}
#else
		if( Game_demo_cut() ){
			Sys->cnt_3 = 173 ;
			break ;
		}
#endif
		Sys->cnt_3 ++ ;
		if( Sys->cnt_3 == 174 ){
			Sys->r_no_4 ++ ;
			Sys->cnt_3 ++ ;
		}
		break ;
	case 2 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_NETWORK ){
			switch( match_IO_read() ){
			case 1 :
				match_IO_get() ;
				break ;
			case 0 :
				GameTransSet( scene_disp_e ) ;
				return ;
			case -1 :
				ret_lobby_init( 0 ) ;
				return ;
			}
		}
#endif
		oder_select() ;
		break ;
	case 3 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_NETWORK ){
			switch( match_IO_read() ){
			case 1 :
				match_IO_get() ;
				break ;
			case 0 :
				GameTransSet( scene_disp_e ) ;
				return ;
			case -1 :
				ret_lobby_init( 0 ) ;
				return ;
			}
		}
#endif
		Sys->cnt_3 ++ ;
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_REPLAY ){
			if( Replay_demo_cut() ){
				Sys->r_no_4 ++ ;
				break ;
			}
		} else if( Game_demo_cut() ){
			Sys->r_no_4 ++ ;
			break ;
		}
#else
		if( Game_demo_cut() ){
			Sys->r_no_4 ++ ;
			break ;
		}
#endif
		if( Sys->cnt_3 == 240 ) CpSnd_st_vo_Req( 0 ) ;
		if( Sys->cnt_3 == 336 ) CpSnd_st_vo_Req( 1 ) ;
		if( Sys->cnt_3 == 650 ) CpSnd_st_vo_Req( 2 ) ;
		if( Sys->cnt_3 == 730 ) Sys->r_no_4 ++ ;
		break ;
	case 4 :
		screen_fade_set( 0, 32, SCREEN_WIPE_OUT_A ) ;
		sdStreamFadeOutN( 60 ) ;
		Sys->r_no_4 ++ ;
		break ;
	case 5 :
		if( screen_fade_ck() ) break ;
		player_work[0].load_pl_type = player_work[0].team_pl_type[player_work[0].team_order[0]] ;
		player_work[0].load_color = player_work[0].team_color[player_work[0].team_order[0]] ;
		player_work[0].load_dm_rate = player_work[0].team_ratio[player_work[0].team_order[0]] ;
		player_work[1].load_pl_type = player_work[1].team_pl_type[player_work[1].team_order[0]] ;
		player_work[1].load_color = player_work[1].team_color[player_work[1].team_order[0]] ;
		player_work[1].load_dm_rate = player_work[1].team_ratio[player_work[1].team_order[0]] ;
		Work_init_all() ;
		Sys->r_no_3 ++ ;
		Sys->r_no_4 = 0 ;
		Sys->no_attend_flag = 1 ;
		sdStreamStopN() ;
		break ;
	}
	Work_move( 5 ) ;
	GameTransSet( scene_disp_e ) ;
}

/*==============================================================*/
/*			The fight, by its step								*/
/*==============================================================*/
static void game_body( void )
{
	static void ( *game_body_jmp[] )( void ) = {
		body_load, body_init, body_sync, body_round, body_main,
		body_wait, body_score, body_exit,
	} ;

	game_body_jmp[Sys->r_no_4]() ;
}

/* the stage's and the fighters' files */
static void body_load( void )
{
	PLAYER_WORK *pl_w ;
	int i ;

	if( LoadBusyCheck() ) return ;
	Sys->r_no_4 ++ ;
	Sys->no_attend_flag = 1 ;
	Sys->game_demo_flag = 1 ;
	edit_player_set( &player_work[0] ) ;
	edit_player_set( &player_work[1] ) ;
	Palette_Init() ;
	Texture_Init() ;
	Work_init_all() ;
	camera_init( 0 ) ;
	bg_set( 0 ) ;
	if( Sys->back_load_flag ){
		scene_load( SCENE_FIGHT_1 ) ;
		scene_load( SCENE_EFFECT ) ;
		scene_load( SCENE_FIGHT_2 ) ;
	} else {
		scene_file_set( SCENE_FIGHT_1 ) ;
		scene_file_set( SCENE_EFFECT ) ;
		scene_file_set( SCENE_FIGHT_2 ) ;
	}
	fog_set_stage() ;
	light_set_stage() ;
	if( Sys->back_load_flag ) scene_load( SCENE_STAGE ) ;
	else scene_file_set( SCENE_STAGE ) ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_TRAINING ) scene_file_set( SCENE_TRAINING ) ;
	nfInit( 1 ) ;
#endif
	char_tex_top = 16 ;
	for( i = 0 ; i < 2 ; i ++ ){
		Player_work_init( i ) ;
		pl_w = &player_work[i] ;
		pl_w->team_no = 0 ;
		pl_w->round_win_cnt = 0 ;
#ifdef TARGET_DC
		if( Sys->cs_mode_flag != HOME_SURVIVAL ) pl_w->keep_sp_gauge = 0 ;
#else
		pl_w->keep_sp_gauge = 0 ;
#endif
		if( Sys->back_load_flag ) pl_data_set( pl_w ) ;
		else pl_data_load( pl_w ) ;
		char_init( &char_data[pl_w->pl_id] ) ;
	}
	pl_sound_load() ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_NETWORK ) Replay_record() ;
	else if( Sys->cs_mode_flag == HOME_REPLAY ) replay_play_init() ;
#endif
	screen_fade_set( -1, 16, SCREEN_WIPE_IN_A ) ;
	if( !Sys->round ){
		if( Sys->battle_type == BATTLE_SINGLE ){
			i = player_work[0].round_win_cnt + player_work[1].round_win_cnt ;
			if( i == Sys->round_mode * 2 - 2 ) Sys->final_round_flag = 1 ;
		} else if( player_work[0].team_no == player_work[0].team_cnt - 1 && player_work[1].team_no == player_work[1].team_cnt - 1 ){
			Sys->final_round_flag = 1 ;
		}
	}
	stage_set_init() ;
}

/* the round's works */
static void body_init( void )
{
	Sys->r_no_4 ++ ;
	Sys->no_attend_flag = 1 ;
	Sys->game_demo_flag = 1 ;
	if( 0 ) Sys->game_demo_flag = 1 ;	/* left out of the build */
	Sys->score_wait = 0 ;
	edit_player_set( &player_work[0] ) ;
	edit_player_set( &player_work[1] ) ;
	round_work_init() ;
	plt_init() ;
#ifdef TARGET_DC
	CS_PauseInit() ;
#endif
	round_timer_type_set() ;
	round_timer_set() ;
#ifdef TARGET_DC
	if( Sys->timer_type < 2 ) Sys->round_timer1 = 0 ;
#endif
	Work_chain_init( 0 ) ;
	Work_chain_init( 1 ) ;
	Work_chain_init( 2 ) ;
	Work_chain_init( 3 ) ;
	Work_chain_init( 4 ) ;
	Work_chain_init( 5 ) ;
	Work_chain_init( 6 ) ;
	Work_chain_init( 8 ) ;
	Hitck_init() ;
	Player_work_init( 0 ) ;
	Player_work_init( 1 ) ;
	WorkStackClear() ;
	net_msg_init() ;
	camera_init( 1 ) ;
	bg_set( stage_type + 8 ) ;
	fog_set_stage() ;
	light_set_stage() ;
	scr_init() ;
	Pit01_set( &player_work[0] ) ;
	Pit01_set( &player_work[1] ) ;
	gauge_frame_set() ;
	Pit02_set() ;
	PullSign() ;
	round_nando() ;
}

static void body_sync( void )
{
	Sys->r_no_4 ++ ;
	Sys->r_no_5 = 0 ;
	Sys->no_attend_flag = 0 ;
	Sys->game_timer = 0 ;
#ifdef CVS2_REV2
	Sys->finish_status = 0 ;
#endif
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_NETWORK ) com_load_set( 0 ) ;
	if( Sys->cs_mode_flag == HOME_TRAINING ){
		Sys->appear_skip = 1 ;
		TrainingWorkSet() ;
	}
#endif
}

/* the round's call, then the fight's, and the stage's song */
static void body_round( void )
{
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_NETWORK ){
		switch( match_IO_read() ){
		case 1 :
			match_IO_get() ;
			Replay_record_net() ;
			break ;
		case 0 :
			patch_version_disp() ;
			GameTransSet( game_disp ) ;
			return ;
		case -1 :
			ret_lobby_init( 0 ) ;
			return ;
		}
	} else if( Sys->cs_mode_flag == HOME_REPLAY && ReplayWork.info.battle_type & 0x10 ){
		Replay_play_main() ;
	}
	patch_version_disp() ;
#endif
	if( !Sys->here_busy_flag ){
		switch( Sys->r_no_5 ){
		case 0 :
			Sys->r_no_5 ++ ;
			player_work[0].in_screen = 1 ;
			player_work[1].in_screen = 1 ;
			sound_unlock() ;
			if( stage_type == 8 ){
#ifdef TARGET_DC
				if( !Sys->round ) bgm_load( BGM_ST08 ) ;
#else
				if( !Sys->round ) bgm_req( BGM_ST08 ) ;
#endif
			}
			break ;
		case 1 :
			Sys->r_no_5 ++ ;
			break ;
		case 2 :
			if( player_work[0].pl_appear_end || player_work[1].pl_appear_end ) break ;
			Sys->r_no_5 ++ ;
			Sys->cnt_3 = 120 ;
			if( !( ( player_work[0].pl_enemy_flag && ( player_work[0].pl_type == PL_SHIN_GOUKI || player_work[0].pl_type == PL_GOD_RUGAL ) )
			 || ( player_work[1].pl_enemy_flag && ( player_work[1].pl_type == PL_SHIN_GOUKI || player_work[1].pl_type == PL_GOD_RUGAL ) ) ) ){
				dm09_round_set() ;
				Sys->cnt_3 = 120 ;
			} else {
#ifdef TARGET_DC
				if( !Sys->round && Sys->cs_mode_flag != HOME_SURVIVAL ) Sys->cnt_3 = 1 ;	/* against a boss the fight starts at once */
#else
				if( !Sys->round ) Sys->cnt_3 = 1 ;	/* against a boss the fight starts at once */
#endif
				else Sys->cnt_3 = 120 ;
			}
			break ;
		case 3 :
			pl_hp_recover() ;
			if( -- Sys->cnt_3 ) break ;
			Sys->r_no_5 ++ ;
			Sys->cnt_3 = 30 ;
			dm09_fight_set() ;
		case 4 :
			pl_hp_recover() ;
			if( -- Sys->cnt_3 ) break ;
			Sys->r_no_4 ++ ;
			Sys->r_no_5 = 0 ;
			Sys->game_demo_flag = 0 ;
#ifdef TARGET_DC
			/* the stage's music again only if its stream failed */
			if( Sys->round && !stream_err_ck() ) break ;
			else if( stage_type == 8 ) break ;
			else if( stage_type == 9 ){
				if( player_work[0].pl_type == PL_SHIN_GOUKI || player_work[1].pl_type == PL_SHIN_GOUKI ) bgm_load( BGM_ST09 ) ;
				else if( player_work[0].pl_type == PL_GOD_RUGAL || player_work[1].pl_type == PL_GOD_RUGAL ) bgm_load( BGM_ST0A ) ;
				else bgm_load( ( Rnd() & 1 ) + BGM_ST09 ) ;
			} else if( stage_type == 10 ){
				bgm_load( BGM_ST0B ) ;
			} else {
				bgm_load( stage_type ) ;
			}
#else
#ifdef CVS2_REV2
			if( Sys->round && !stream_err_ck() ) break ;
#else
			if( Sys->round ) break ;
#endif
			else if( stage_type == 8 ) break ;
			else if( stage_type == 9 ){
				if( player_work[0].pl_type == PL_SHIN_GOUKI || player_work[1].pl_type == PL_SHIN_GOUKI ) bgm_req( BGM_ST09 ) ;
				else if( player_work[0].pl_type == PL_GOD_RUGAL || player_work[1].pl_type == PL_GOD_RUGAL ) bgm_req( BGM_ST0A ) ;
				else bgm_req( ( Rnd() & 1 ) + BGM_ST09 ) ;
			} else if( stage_type == 10 ){
				bgm_req( BGM_ST0B ) ;
			} else {
				bgm_req( stage_type ) ;
			}
#endif
			break ;
		}
#ifdef TARGET_DC
		training_check() ;
#endif
		game_move_sub() ;
		game_sort_sub() ;
	}
	GameTransSet( game_disp ) ;
}

/* the fight, until a round's end */
static void body_main( void )
{
	PLAYER_WORK *pl, *em ;
	Sint8 side ;

	if( Sys->here_busy_flag ) goto trans ;	/* nothing moves while here_busy_flag is set */
#ifdef TARGET_DC
	if( !Sys->round_clr_flag ) CS_PauseCheck() ;
	if( CS_Pause_Work.pause_flag ){
		CS_PauseMove() ;
		if( !CS_Pause_Work.pause_flag ) return ;
		if( SystemSleep ) return ;
		if( Sys->cs_mode_flag == HOME_SURVIVAL ) suv_disp_timer() ;
		if( CS_Pause_Work.pause_flag || !Sys->r_no_4 ){
			GameTransSet( game_disp ) ;
			return ;
		}
	}
	if( Sys->cs_mode_flag == HOME_NETWORK ){
		switch( match_IO_read() ){
		case 1 :
			match_IO_get() ;
			Replay_record_net() ;
			break ;
		case 0 :
			GameTransSet( game_disp ) ;
			return ;
		case -1 :
			ret_lobby_init( 0 ) ;
			return ;
		}
	} else if( Sys->cs_mode_flag == HOME_REPLAY && ReplayWork.info.battle_type & 0x10 ){
		Replay_play_main() ;
	}
#endif
	Sys->game_timer ++ ;
	if( ++ Sys->stage_timer > 0xfffffff0 ) Sys->stage_timer = 0xfffffff0 ;
	turbo_check() ;
again :	/* once more while turbo_flag asks for another frame */
#ifdef TARGET_DC
	training_check() ;
#endif
	game_round_end_ck() ;
	if( Sys->round_clr_flag ){
		Sys->r_no_4 ++ ;
		Sys->r_no_5 = 0 ;
		Sys->r_no_6 = 0 ;
		Sys->r_no_7 = 0 ;
		Sys->cnt_4 = 300 ;
		Sys->cnt_5 = 1800 ;
		Sys->no_attend_flag = 1 ;
		Sys->game_demo_flag = 1 ;
		Sys->ko_na_request = 0 ;
		game_round_next() ;
		call_finish_set( Sys->ko_status ) ;
		if( Sys->stage_clr_flag != 3 ){
			side = Sys->stage_clr_flag & 1 ? 0 : 1 ;
			pl = &player_work[side] ;
			em = pl->vs_player ;
			Sys->last_enemy = em->team_pl_type[em->team_order[em->team_no]] ;
		}
	}
	nando_move() ;
	game_move_sub() ;
	if( Sys->turbo_flag && !Sys->round_clr_flag ){
		Sys->turbo_flag = 0 ;
		Sys->first_flag = 1 ;
		goto again ;
	}
	game_sort_sub() ;
	akebono_pull() ;
trans :
	GameTransSet( game_disp ) ;
}

/* the round's end, until the fighters' poses are done */
static void body_wait( void )
{
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_NETWORK ){
		switch( match_IO_read() ){
		case 1 :
			match_IO_get() ;
			Replay_record_net() ;
			break ;
		case 0 :
			GameTransSet( scene_disp_f ) ;
			GameTransSet( game_disp ) ;
			return ;
		case -1 :
			ret_lobby_init( 0 ) ;
			return ;
		}
	} else if( Sys->cs_mode_flag == HOME_REPLAY && ReplayWork.info.battle_type & 0x10 ){
		Replay_play_main() ;
	}
#endif
	if( akebono_move() ) ;	/* the round still ending */
	else {
		if( !Sys->slow_busy_flag ){
			if( Sys->cnt_4 ) Sys->cnt_4 -- ;
			if( Sys->cnt_5 ) Sys->cnt_5 -- ;
			if( !Sys->slow_timer0 && !Sys->ko_na_request ){
				Sys->ko_na_request = 1 ;
				if( Sys->akebono_type ){
					if( Sys->akebono_type == 1 ) CpSnd_na_vo_Req( 0x8b, 8 ) ;
					else CpSnd_na_vo_Req( 0x8a, 8 ) ;
				}
			}
		}
		if( next_score_ck() || !Sys->cnt_5 ){
			Sys->r_no_4 ++ ;
			Sys->r_no_5 = 0 ;
			Sys->cnt_7 = 1 ;
			if( !Sys->stage_clr_flag ) Sys->cnt_4 = 160 ;
			else Sys->cnt_4 = 300 ;
			Sys->cnt_6 = 16 ;
			Sys->cnt_4 += Sys->cnt_6 ;
			ClearBonusCalc( Sys->win_player ) ;
			next_demo_ck() ;
#ifdef CVS2_REV2
			easy_boss_sel() ;
#endif
		}
	}
	game_move_sub() ;
	game_sort_sub() ;
	GameTransSet( game_disp ) ;
}

/* the round's bonuses shown, a key hurrying them, and the fade out */
static void body_score( void )
{
#ifdef TARGET_DC
	PLAYER_WORK *w ;
	int ctr ;

	if( Sys->cs_mode_flag == HOME_NETWORK ){
		switch( match_IO_read() ){
		case 1 :
			match_IO_get() ;
			Replay_record_net() ;
			break ;
		case 0 :
			GameTransSet( game_disp ) ;
			return ;
		case -1 :
			ret_lobby_init( 0 ) ;
			return ;
		}
	} else if( Sys->cs_mode_flag == HOME_REPLAY && ReplayWork.info.battle_type & 0x10 ){
		Replay_play_main() ;
	}
#endif
	switch( Sys->r_no_5 ){
	case 0 :
		Sys->r_no_5 ++ ;
		Sys->cnt_5 = 180 ;
		SignBoardSet( Sys->win_player, 0 ) ;
#ifdef TARGET_DC
		/* survival: the winner's vitality bonus, kept to its most */
		if( Sys->cs_mode_flag == HOME_SURVIVAL ){
			for( ctr = 0 ; ctr < 2 ; ctr ++ ){
				w = &player_work[ctr] ;
				w->keep_sp_gauge = w->sp_gauge ;
				if( Sys->win_player == ctr ){
					w->pl_demo_bit |= 16 ;
					w->recover_damage = recover_hp_calc_s( w ) ;
					w->keep_damage_new = w->damage_new + w->recover_damage ;
					if( w->keep_damage_new > w->damage_max ){
						w->recover_damage = w->damage_max - w->damage_new ;
						w->keep_damage_new = w->damage_max ;
					}
				} else {
					w->pl_demo_bit &= ~16 ;
					w->keep_damage_new = w->damage_max ;
					w->recover_damage = 0 ;
					w->keep_sp_gauge = 0 ;
				}
			}
		}
#endif
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
		break ;
	case 1 :
		Sys->cnt_4 -- ;
		if( -- Sys->cnt_6 <= 0 ) Sys->r_no_5 ++ ;
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
		break ;
	case 2 :
		if( body_score_sub() ) Sys->cnt_4 = 151 ;
		if( -- Sys->cnt_4 == 150 ){
			Sys->r_no_5 ++ ;
			SignBoardSet( Sys->win_player, 1 ) ;
		}
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
		break ;
	case 3 :
		if( Sys->cnt_4 == 140 ) Sys->r_no_5 ++ ;
		Sys->cnt_4 -- ;
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
		break ;
	case 4 :
		if( body_score_sub() ){
			Sys->cnt_4 = 60 ;
			SignBoardErase( Sys->win_player ) ;
		}
		if( Sys->cnt_4 == 60 ) Sys->r_no_5 ++ ;
		Sys->cnt_4 -- ;
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
		break ;
	case 5 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_SURVIVAL ) pl_hp_recover() ;
		Sys->cnt_5 -- ;
		if( Sys->score_wait == 3 || Sys->cnt_5 < 0 ){
			Sys->r_no_5 ++ ;
			if( Sys->cs_mode_flag == HOME_NETWORK ) com_load_set( 1 ) ;
		}
		easy_boss_sel() ;
#else
		Sys->cnt_5 -- ;
		if( Sys->score_wait == 3 || Sys->cnt_5 < 0 ) Sys->r_no_5 ++ ;
#ifdef CVS2_REV2
		easy_boss_sel() ;
#endif
#endif
		break ;
	case 6 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_SURVIVAL ) pl_hp_recover() ;
#endif
		if( -- Sys->cnt_4 < 0 ){
			Sys->r_no_5 ++ ;
			Sys->cnt_4 = 42 ;
#ifdef TARGET_DC
			if( !( !Sys->entry_flag && Sys->stage_clr_flag && Sys->win_player == -1 ) || Sys->cs_mode_flag == HOME_SURVIVAL ){
#else
			if( !( !Sys->entry_flag && Sys->stage_clr_flag && Sys->win_player == -1 ) ){
#endif
				if( !Sys->next_ending && !Sys->boss_demo_flag ) screen_fade_set( 0, 32, SCREEN_WIPE_OUT_A ) ;
				else if( Sys->next_ending ){
					if( Sys->ending_type == 3 ) screen_fade_set( 0xff000000, 16, SCREEN_FADE_OUT ) ;
					else if( Sys->ending_type == 4 ) screen_fade_set( 0xffff0000, 16, SCREEN_FADE_OUT ) ;
					else screen_fade_set( -1, 16, SCREEN_FADE_OUT ) ;
				} else screen_fade_set( -1, 16, SCREEN_FADE_OUT ) ;
			}
#ifdef TARGET_DC
			else if( Sys->cs_mode_flag ) screen_fade_set( 0, 32, SCREEN_WIPE_OUT_A ) ;
#endif
			if( Sys->stage_clr_flag ) sdStreamFadeOutN( 32 ) ;
			se_all_off() ;
		}
		break ;
	case 7 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_SURVIVAL ) pl_hp_recover() ;
#endif
		if( -- Sys->cnt_4 >= 0 ){
			GameTransSet( game_disp ) ;
			return ;
		}
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_NETWORK ) Replay_record_pause() ;
		else if( Sys->cs_mode_flag == HOME_REPLAY ) Replay_play_pause() ;
#endif
		Sys->r_no_4 ++ ;
		return ;
	}
	game_move_sub() ;
	game_sort_sub() ;
	GameTransSet( game_disp ) ;
}

/*==============================================================*/
/*			After a round: the next round, the next match, the	*/
/*			ending, or the continue								*/
/*==============================================================*/
static void body_exit( void )
{
	PLAYER_WORK *p0, *p1, *pl_w ;
	int ctr ;

#ifdef CVS2_REV2
	if( LoadBusyCheck() ) return ;
#endif
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_NETWORK ) Replay_record_continue() ;
	else if( Sys->cs_mode_flag == HOME_REPLAY ) Replay_play_continue() ;
#endif
	p0 = &player_work[0] ;
	p1 = &player_work[1] ;
	Sys->r_no_5 = Sys->r_no_6 = Sys->r_no_7 = 0 ;
	Sys->cnt_7 = 0 ;
	Sys->score_wait = 0 ;
	if( Sys->stage_clr_flag ){
#ifdef TARGET_DC
		/* the modes that end without the next fight */
		switch( Sys->cs_mode_flag ){
		case HOME_ARCADE :
		case HOME_GROOVE_EDIT :
		case HOME_COLOR_EDIT :
		case HOME_OPTION :
			break ;
		case HOME_TRAINING :
			ToSelect() ;
			break ;
		case HOME_SURVIVAL :
			if( Sys->next_ending || Sys->stage_clr_flag == 3 ){
				Sys->r_no_3 ++ ;
				Sys->r_no_4 = 0 ;
				Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
				return ;
			}
			break ;
		case HOME_VERSUS :
			Sys->r_no_3 = 5 ;
			Sys->r_no_4 = 0 ;
			Sys->battle_cnt ++ ;
			if( Sys->battle_cnt > 99 ) Sys->battle_cnt = 99 ;
			if( Sys->stage_clr_flag != 3 ) Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
			replay_net_end() ;
			return ;
		case HOME_NETWORK :
			Sys->rebattle_flag = ReBattle_Rule_Check() ;
			if( Sys->stage_clr_flag != 3 ) Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
			if( Sys->win_player != -1 ){
				Sys->r_no_3 ++ ;
				Sys->r_no_4 = 0 ;
			} else {
				Sys->r_no_3 = 6 ;
				Sys->r_no_4 = 0 ;
				if( Sys->rebattle_flag ) ToSelect() ;
			}
			replay_net_end() ;
			return ;
		case HOME_REPLAY :
			Sys->r_no_3 = 8 ;
			Sys->r_no_4 = 0 ;
			if( Sys->stage_clr_flag != 3 ) Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
			Replay_stop() ;
			return ;
		}
#endif
		if( Sys->next_ending ){
			ending_set() ;
			Sys->r_no_2 = 4 ;
			Sys->r_no_3 = Sys->r_no_4 = 0 ;
			Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
		} else if( Sys->stage_clr_flag == 3 || Sys->event_flag ){
			if( Sys->boss_mode_flag ){
				Sys->r_no_2 = 5 ;
				Sys->r_no_3 = 0 ;
			} else {
				Sys->r_no_2 = 3 ;
				Sys->r_no_3 = 4 ;
			}
			Sys->r_no_4 = 0 ;
			Sys->complete_cnt = 0 ;
		} else {
			Sys->r_no_3 ++ ;
			Sys->r_no_4 = 0 ;
			Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
			if( Sys->cpu_here_flag ){
				if( !Sys->vs_flag ){
					if( !Sys->win_player ) p0->pl_demo_bit |= 32 ;
					else p1->pl_demo_bit |= 32 ;
					if( Sys->entry_flag ){
						if( Sys->entry_flag == 1 ) player_work[0].pl_demo_bit |= 64 ;
						else player_work[1].pl_demo_bit |= 64 ;
					}
				}
			} else if( !Sys->vs_flag ){
				if( !Sys->win_player ) p0->my_stage_num ++ ;
				else p1->my_stage_num ++ ;
			}
			if( Sys->vs_flag || player_work[Sys->win_player].pl_enemy_flag || !Sys->complete_flag ) Sys->complete_cnt = 0 ;
			Sys->cpu_here_flag = 0 ;
			next_stage_set( &player_work[Sys->win_player] ) ;
#ifdef CVS2_REV2
			if( Sys->entry_flag && !Sys->back_load_flag ) load_player_face( 1 << ( 1 - Sys->win_player ) ) ;
#else
			if( Sys->entry_flag ) load_player_face( 1 << ( 1 - Sys->win_player ) ) ;
#endif
			if( Sys->boss_demo_flag ){
				Sys->r_no_3 = 4 ;
				Sys->r_no_4 = 0 ;
			}
		}
	} else {
		Sys->r_no_4 = 1 ;
		Sys->round ++ ;
		if( Sys->battle_type == BATTLE_SINGLE ){
			ctr = p0->round_win_cnt + p1->round_win_cnt ;
			if( ctr == Sys->round_mode * 2 - 2 ) Sys->final_round_flag = 1 ;
		} else if( p0->team_no == p0->team_cnt - 1 && p1->team_no == p1->team_cnt - 1 ){
			Sys->final_round_flag = 1 ;
		}
		for( ctr = 0 ; ctr < 2 ; ctr ++ ){
			pl_w = &player_work[ctr] ;
#ifdef TARGET_DC
			/* survival's bonus was given as the fight ended */
			if( Sys->cs_mode_flag != HOME_SURVIVAL ){
				pl_w->keep_sp_gauge = pl_w->sp_gauge ;
				if( Sys->win_player == ctr ){
					pl_w->keep_damage_new = pl_w->damage_new ;
					pl_w->recover_damage = recover_hp_calc() ;
				} else {
					pl_w->keep_damage_new = pl_w->damage_max ;
					pl_w->recover_damage = 0 ;
				}
			}
#else
			pl_w->keep_sp_gauge = pl_w->sp_gauge ;
			if( Sys->win_player == ctr ){
				pl_w->keep_damage_new = pl_w->damage_new ;
				pl_w->recover_damage = recover_hp_calc() ;
			} else {
				pl_w->keep_damage_new = pl_w->damage_max ;
				pl_w->recover_damage = 0 ;
			}
#endif
			Player_work_init( ctr ) ;
		}
		if( Sys->win_player == -1 ){
			pl_data_copy( &player_work[0] ) ;
			pl_data_set( &player_work[0] ) ;
			pl_data_load( &player_work[1] ) ;
		} else if( !Sys->win_player ){
			pl_data_copy( &player_work[1] ) ;
			pl_data_set( &player_work[1] ) ;
		} else {
			pl_data_copy( &player_work[0] ) ;
			pl_data_set( &player_work[0] ) ;
		}
		pl_sound_load() ;
		round_end_nando() ;
		reload_flag = 8 ;
		screen_fade_set( 0, 32, SCREEN_WIPE_IN_A ) ;
	}
}

/* the winner's scene after a match won */
static void clear_demo( void )
{
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_SURVIVAL ) SurvivalClearDemo() ;
	else win_main() ;
#else
	win_main() ;
#endif
}

/* the ending's talks, then the next match's start */
static void boss_demo( void )
{
	PLAYER_WORK *pl_w ;

	switch( Sys->r_no_4 ){
	case 0 :
		if( !Dm20_01_set() ) break ;
		Sys->r_no_4 ++ ;
		break ;
	case 1 :
		if( !Dm22_set() ) break ;
		Sys->r_no_4 ++ ;
		break ;
	case 2 :
		if( Sys->boss_talk_no > 1 ) Sys->r_no_4 ++ ;
		else Sys->r_no_4 = 99 ;
		break ;
	case 3 :
		if( !Dm23_set() ) break ;
		Sys->r_no_4 ++ ;
	case 4 :
		if( Sys->boss_talk_no == 2 ){
			if( !Dm24_set() ) break ;
		} else {
			if( !Dm25_set() ) break ;
		}
	case 99 :
		pl_w = &player_work[Sys->win_player] ;
		pl_w->team_order[0] = 0 ;
		pl_w->team_order[1] = 1 ;
		pl_w->team_order[2] = 2 ;
		Work_init_all() ;
		Sys->r_no_3 = 0 ;
		Sys->r_no_4 = 0 ;
		Sys->r_no_5 = 0 ;
		Sys->cnt_3 = 0 ;
		Sys->cnt_4 = 0 ;
		Sys->cnt_5 = 0 ;
		Sys->no_attend_flag = 1 ;
		break ;
	}
}

static void replay_save( void )
{
#ifdef TARGET_DC
	VersusResult() ;
#else
	ToSelect() ;
#endif
}

static void replay_resave( void )
{
#ifdef TARGET_DC
	ReplayResult() ;
#else
	ToSelect() ;
#endif
}

/* empty; on the Dreamcast, the network game's continue */
static void net_wait( void )
{
#ifdef TARGET_DC
	switch( rebattle_check() ){
	case 0 :
		break ;
	case 1 :
		COM_R_No_5 = 0 ;
		ToSelect() ;
		break ;
	case 3 :
		return ;
	case 4 :
		if( net_no_outside ){
			COM_R_No_5 = 0 ;
			Sys->r_no_2 = 5 ;
			Sys->r_no_3 = 0 ;
			Sys->r_no_4 = 0 ;
			Sys->r_no_5 = 0 ;
			Sys->r_no_6 = 0 ;
			Sys->r_no_7 = 0 ;
			if( Sys->back_load_flag ) scene_file_req( SCENE_RESULT_2 ) ;
		} else {
			Sys->game_status = PLAY_TEST ;
			Sys->r_no_0 = 3 ;
			Sys->r_no_1 = 7 ;
			Sys->r_no_3 = 2 ;
			Sys->r_no_4 = 2 ;
			Sys->r_no_5 = 0 ;
			Sys->r_no_6 = 0 ;
			Sys->r_no_7 = 0 ;
			Sys->cnt_0 = 0 ;
			Sys->cnt_1 = 0 ;
			Sys->cnt_2 = 0 ;
			Sys->cnt_3 = 0 ;
		}
		break ;
	}
	Work_move( 5 ) ;
	Work_move( 3 ) ;
	GameTransSet( scene_disp_h ) ;
#endif
}

/****************************************************************/
/*			A round's work cleared								*/
/****************************************************************/
void round_work_init( void )
{
	Sys->akebono_timer = 0 ;
	Sys->akebono_type = 0 ;
	Sys->slow_busy_flag = 0 ;
	Sys->slow_timer0 = 0 ;
	Sys->slow_timer1 = 0 ;
	Sys->slow_timer2 = 0 ;
	Sys->first_attack = 0 ;
	Sys->round_clr_flag = 0 ;
	Sys->time_over_flag = 0 ;
	Sys->draw_game_flag = 0 ;
	Sys->appear_skip = 0 ;
	Sys->stage_timer = 0 ;
	round_timer_set() ;
	round_timer_type_set() ;
#ifdef TARGET_DC
	if( Sys->timer_type < 2 ) Sys->round_timer1 = 0 ;
#endif
	turbo_init() ;
	player_work[0].in_screen = 0 ;
	player_work[0].win_flag = 0 ;
	player_work[1].in_screen = 0 ;
	player_work[1].win_flag = 0 ;
}

/* 1 for start or a button */
static int body_score_sub( void )
{
	int flag = 0 ;

#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_SURVIVAL ) pl_hp_recover() ;
	else if( Game_demo_cut() ) flag = 1 ;
#else
	if( Game_demo_cut() ) flag = 1 ;
#endif
	return flag ;
}

/* the frames of the clock's count, by the time speed setting */
static void round_timer_set( void )
{
	Sys->round_timer1 = round_timer_tbl[Sys->timer_level] ;
}

/* the round's time */
static void round_timer_type_set( void )
{
	Sys->round_timer0 = round_time_tbl[Sys->timer_type] ;
}

/* the clock's tenths of a second */
Sint16 round_timer_calc( void )
{
	return ( Sys->round_timer1 * 10 - 1 ) / round_timer_tbl[Sys->timer_level] % 10 ;
}

#if defined( CVS2_CHEATS ) || defined( HOST_PORT )
/*==============================================================*/
/*			Cheats: infinite vitality and gauge, each for a side	*/
/*			alone, and an endless clock. Each is a bit of		*/
/*			cheat_flags. The ports take them from the host (F1's	*/
/*			CHEATS, the same bits as naomi_host.h's); other		*/
/*			builds have them all on when CVS2_CHEATS is defined,	*/
/*			else none.											*/
/*==============================================================*/
#define CHEAT_VITAL( side )	( 1 << ( side ) )	/* vitality kept full: bit 0 side 0, bit 1 side 1 */
#define CHEAT_GAUGE( side )	( 4 << ( side ) )	/* power gauge kept full, whatever the groove: bits 2 and 3 */
#define CHEAT_TIME	16	/* the clock held at its start */
#define CHEAT_ALL	( CHEAT_VITAL( 0 ) | CHEAT_VITAL( 1 ) | CHEAT_GAUGE( 0 ) | CHEAT_GAUGE( 1 ) | CHEAT_TIME )

#ifdef HOST_PORT
#define cheat_flags	host_cheats
#else
static const Uint8 cheat_flags = CHEAT_ALL ;
#endif

static void cheat_apply( void )
{
	PLAYER_WORK *w ;
	int i ;

	for( i = 0 ; i < 2 ; i ++ ){
		w = &player_work[i] ;
		if( ( cheat_flags & CHEAT_VITAL( i ) ) && w->damage_new >= 0 ){
			w->damage_new = w->damage_max ;
			w->damage_old = w->damage_max ;	/* so the bar's red part doesn't show */
		}
		if( ( cheat_flags & CHEAT_GAUGE( i ) ) && w->damage_new >= 0 ){
			/* the same top-ups as the Dreamcast training's "kept full" (training_check), by groove */
			switch( w->gauge_type ){
			case 0 :
				super_calc( w, 168 ) ;
				break ;
			case 1 :
				super_calc( w, 144 ) ;
				break ;
			case 2 :
				super_calc( w, 192 ) ;
				break ;
			case 3 :
				if( w->sp_gauge != 100 ){
					super_calc( w, 100 ) ;
					sp_gauge_up( w ) ;
				}
				break ;
			case 4 :
				if( !w->power_up_flag ) super_calc( w, 216 ) ;
				break ;
			case 5 :
				if( w->sp_gauge != 72 ){
					super_calc( w, 72 ) ;
					sp_gauge_up( w ) ;
				}
				break ;
			}
		}
	}
	if( ( cheat_flags & CHEAT_TIME ) && Sys->timer_type != 3 ){
		Sys->round_timer0 = round_time_tbl[Sys->timer_type] ;
	}
}
#endif

/*==============================================================*/
/*			A frame of the fight: the fighters, their hits,		*/
/*			the screen and the works' lists						*/
/*==============================================================*/
static void game_move_sub( void )
{
#if defined( CVS2_CHEATS ) || defined( HOST_PORT )
	cheat_apply() ;	/* before the hits, so none can take a fighter from full to beaten */
#endif
	Sys->slow_busy_flag = 0 ;
	if( Sys->slow_timer0 != 0 ){
		if( -- Sys->slow_timer1 == 0 ){
			Sys->slow_timer0 -- ;
			Sys->slow_timer1 = Sys->slow_timer2 ;
		} else {
			Sys->slow_busy_flag = 1 ;
		}
	}
	move_player_work() ;
	if( !Sys->slow_busy_flag ){
		oshi_move() ;
		hit_ck0() ;
		plt_move() ;
		ScrollMainMove() ;
		camera_move( 1 ) ;
		fog_move() ;
		if( !( player_work[0].pl_special_req | player_work[1].pl_special_req ) ){
			stage_set_move() ;
			Hitck_move( W_SHOT ) ;
			Work_move( 1 ) ;
			Work_move( 4 ) ;
			Work_move( 7 ) ;
		}
		Work_move( 0 ) ;
		Work_move( 3 ) ;
	}
	Work_move( 2 ) ;
	Work_move( 5 ) ;
	Work_move( 6 ) ;
#ifdef HOST_PORT
	if( host_framedata ) framedata_move() ;
	if( host_inputs ) inputs_move() ;
#endif
#ifdef TARGET_DC
	suv_disp_timer() ;
#endif
	SerifuMove() ;
}

/* and its draw */
static void game_sort_sub( void )
{
	WorkStackClear() ;
	Player_trans() ;
	Hitck_trans( W_SHOT ) ;
	Work_trans( 0 ) ;
	Work_trans( 1 ) ;
	Work_trans( 2 ) ;
	Work_trans( 3 ) ;
	Work_trans( 4 ) ;
	WorkStackSort() ;
}

/* the clock run down, and the round's end when it runs out or a fighter is beaten */
static void game_round_end_ck( void )
{
	if( Sys->timer_type != 3 && !Sys->akebono_timer && !( player_work[0].pl_special_req | player_work[1].pl_special_req ) ){
		if( -- Sys->round_timer1 < 0 ){
			round_timer_set() ;
			if( -- Sys->round_timer0 < 0 ){
				Sys->round_clr_flag = 1 ;
				Sys->time_over_flag = 1 ;
				Sys->round_timer0 = 0 ;
				Sys->round_timer1 = 0 ;
			}
		}
	}
#ifdef TARGET_DC
	/* the frames played, held at their most (survival's time) */
	Sys->game_play_time ++ ;
	if( Sys->game_play_time < 0 ) Sys->game_play_time = 0x7fffffff ;
#endif
	if( player_work[0].damage_new < 0 || player_work[1].damage_new < 0 ){
		Sys->round_clr_flag = 1 ;
		Sys->game_demo_flag = 1 ;
	}
}

/*==============================================================*/
/*			The round's winner, by the vitality left, its win	*/
/*			counted, the loser's next member, and the files of	*/
/*			the next fight asked for							*/
/*==============================================================*/
static void game_round_next( void )
{
	PLAYER_WORK *pl_w, *em ;
	int dm_p1, dm_p2, vital ;

	pl_w = &player_work[0] ;
	em = &player_work[1] ;
	dm_p1 = ( vital = pl_w->damage_new ) * 100 / pl_w->damage_max ;
	dm_p2 = em->damage_new * 100 / em->damage_max ;
	if( vital < 0 ) dm_p1 = -1 ;
	if( em->damage_new < 0 ) dm_p2 = -1 ;
	if( pl_w->damage_new < 0 && em->damage_new < 0 ){
		pl_w->win_flag = -1 ;
		em->win_flag = -1 ;
		Sys->win_player = -1 ;
		Sys->ko_status = 1 ;
	} else if( dm_p1 == dm_p2 ){
		pl_w->win_flag = -1 ;
		em->win_flag = -1 ;
		Sys->win_player = -1 ;
		Sys->ko_status = 2 ;
	} else {
		if( dm_p1 > dm_p2 ){
			pl_w->win_flag = 1 ;
			em->win_flag = 2 ;
			Sys->win_player = 0 ;
		} else {
			pl_w->win_flag = 2 ;
			em->win_flag = 1 ;
			Sys->win_player = 1 ;
		}
		if( Sys->time_over_flag ) Sys->ko_status = 3 ;
		else Sys->ko_status = 0 ;
	}
	Sys->complete_flag = 0 ;
	if( Sys->win_player ){
		round_win_cnt_up( em ) ;
		stage_clr_check( pl_w, em ) ;
	}
	if( Sys->win_player != 1 ){
		round_win_cnt_up( pl_w ) ;
		stage_clr_check( em, pl_w ) ;
	}
#ifdef TARGET_DC
	/* the wins a person's side counts, by the mode */
	switch( Sys->cs_mode_flag ){
	case HOME_ARCADE :
		if( Sys->vs_flag ){
			if( Sys->entry_flag == 1 ){
				player_work[0].win_cnt ++ ;
				if( player_work[0].win_cnt > 99 ) player_work[0].win_cnt = 99 ;
			} else if( Sys->entry_flag == 2 ){
				player_work[1].win_cnt ++ ;
				if( player_work[1].win_cnt > 99 ) player_work[1].win_cnt = 99 ;
			}
		}
		break ;
	case HOME_VERSUS :
		if( Sys->battle_cnt >= 99 ) break ;
	case HOME_NETWORK :
		if( Sys->entry_flag == 1 ){
			player_work[0].win_cnt ++ ;
			if( player_work[0].win_cnt > 99 ) player_work[0].win_cnt = 99 ;
		} else if( Sys->entry_flag == 2 ){
			player_work[1].win_cnt ++ ;
			if( player_work[1].win_cnt > 99 ) player_work[1].win_cnt = 99 ;
		}
		break ;
	case HOME_SURVIVAL :
		if( Sys->entry_flag == 1 ){
			player_work[0].surv_win_cnt ++ ;
			if( player_work[0].surv_win_cnt > 999 ) player_work[0].surv_win_cnt = 999 ;
		} else if( Sys->entry_flag == 2 ){
			player_work[1].surv_win_cnt ++ ;
			if( player_work[1].surv_win_cnt > 999 ) player_work[1].surv_win_cnt = 999 ;
		}
		break ;
	}
#else
	if( Sys->vs_flag ){
		if( Sys->entry_flag == 1 ){
			player_work[0].win_cnt ++ ;
			if( player_work[0].win_cnt > 99 ) player_work[0].win_cnt = 99 ;
		} else if( Sys->entry_flag == 2 ){
			player_work[1].win_cnt ++ ;
			if( player_work[1].win_cnt > 99 ) player_work[1].win_cnt = 99 ;
		}
	}
#endif
	if( Sys->win_player != -1 ) round_end_nando() ;
	if( !Sys->stage_clr_flag ){
		if( !Sys->win_player ) load_req_player( em, em->load_pl_type, 1 ) ;
		else load_req_player( pl_w, pl_w->load_pl_type, 1 ) ;
#ifdef TARGET_DC
	} else if( Sys->back_load_flag ){
		/* the files of the scene after the match */
		switch( Sys->cs_mode_flag ){
		case HOME_ARCADE :
		case HOME_NETWORK :
			scene_file_req( SCENE_RESULT_1 ) ;
			scene_file_req( SCENE_RESULT_2 ) ;
			country_file_req() ;
			break ;
		case HOME_SURVIVAL :
			scene_file_req( SCENE_SURVIVAL ) ;
			break ;
		case HOME_VERSUS :
		case HOME_REPLAY :
		case HOME_TRAINING :
		case HOME_COLOR_EDIT :
		case HOME_GROOVE_EDIT :
		case HOME_OPTION :
			break ;
		}
	}
#elif defined( CVS2_REV2 )
	} else if( Sys->back_load_flag ){
		scene_file_req( SCENE_RESULT_1 ) ;
		scene_file_req( SCENE_RESULT_2 ) ;
		country_file_req() ;
	}
#else
	} else if( Sys->stage_clr_flag == 3 || Sys->event_flag ){
		if( Sys->back_load_flag ){
			scene_file_req( SCENE_RESULT_1 ) ;
			scene_file_req( SCENE_RESULT_2 ) ;
		}
	} else if( Sys->back_load_flag ){
		scene_file_req( SCENE_RESULT_1 ) ;
	}
#endif
}

/* a match won: a boss next, the ending, and its kind by the boss beaten */
static void next_demo_ck( void )
{
	PLAYER_WORK *em ;

	if( !Sys->stage_clr_flag ) return ;
#ifdef TARGET_DC
	/* survival ends with its ending once every fighter is beaten */
	if( Sys->cs_mode_flag == HOME_SURVIVAL ){
		if( Sys->stage > 46 && !Sys->battle_type && Sys->entry_flag ) Sys->next_ending = 1 ;
		return ;
	}
#endif
	BossBattleCheck() ;
	if( Sys->boss_demo_flag || Sys->cpu_here_flag ) return ;
	if( !Sys->vs_flag && Sys->entry_flag ){
		if( Sys->stage > 3 ) Sys->next_ending = 1 ;
	}
	Sys->end_pl_id = Sys->win_player ;
	Sys->ending_type = 0 ;
	em = player_work[Sys->win_player].vs_player ;
	if( player_work[Sys->win_player].pl_demo_bit & 2 ){
		switch( em->team_pl_type[0] ){
		case PL_AKUMA :
			Sys->ending_type = 1 ;
			break ;
		case PL_RUGAL :
			Sys->ending_type = 2 ;
			break ;
		case PL_SHIN_GOUKI :
			Sys->ending_type = 3 ;
			break ;
		case PL_GOD_RUGAL :
			Sys->ending_type = 4 ;
			break ;
		}
	}
}

/* each fighter's vitality filled by its bonus, 100 a frame */
static void pl_hp_recover( void )
{
	PLAYER_WORK *w ;
	int max_damage ;
	int i ;

	for( i = 0 ; i < 2 ; i ++ ){
		w = &player_work[i] ;
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_SURVIVAL && w->pl_enemy_flag ) continue ;
		if( Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_REPLAY ) max_damage = w->vs_damage_max ;
		else max_damage = w->damage_max ;
#else
		max_damage = w->damage_max ;
#endif
		if( w->recover_damage ){
			if( w->damage_new != max_damage ){
				w->damage_new += 100 ;
				w->recover_damage -= 100 ;
				if( w->damage_new > max_damage ){
					w->damage_new = max_damage ;
					w->recover_damage = 0 ;
				}
			} else {
				w->recover_damage = 0 ;
			}
		}
	}
}

/* the vitality the winner gets back, by the time left */
static Sint16 recover_hp_calc( void )
{
	Sint16 n ;

	if( Sys->timer_type == 3 ){
		n = 1600 ;
	} else {
		if( Sys->round_timer0 >= 0 ) n = ( Sys->round_timer0 + 1 ) * 300 / ( round_time_tbl[Sys->timer_type] + 1 ) / 10 ;
		else n = 0 ;
		n *= 100 ;
	}
	return n ;
}

#ifdef TARGET_DC
/* the same on the Dreamcast, by the time left, the wins, the setting, and every tenth win of single matches */
static Sint16 recover_hp_calc_s( register PLAYER_WORK *pl )
{
	static Sint16 bonus_pts_tbl[4] = { 0, 1000, 2000, 3000 } ;
	register Sint16 ret_hp ;
	Sint16 m ;

	if( Sys->timer_type == 3 ) ret_hp = 0 ;	/* no clock: no bonus */
	else {
		if( Sys->round_timer0 >= 0 ) ret_hp = Sys->round_timer0 * 2.0f / round_time_tbl[Sys->timer_type] * 10.0f ;
		else ret_hp = 0 ;
		ret_hp *= 100 ;
		m = 100 - pl->my_stage_num * 5 ;
		if( m < 10 ) m = 10 ;
		ret_hp = ret_hp + m * 100 + bonus_pts_tbl[Sys->finish_status & 3] ;
		if( Sys->battle_type == BATTLE_SINGLE ){
			if( !( ( pl->my_stage_num + 1 ) % 50 ) ) ret_hp += ret_hp / 2 ;
			else if( !( ( pl->my_stage_num + 1 ) % 10 ) ) ret_hp += ret_hp / 5 ;
		}
	}
	return ret_hp ;
}
#endif

/* w lost to em: its next member, or its team beaten */
static void stage_clr_check( PLAYER_WORK *w, PLAYER_WORK *em )
{
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_SURVIVAL ){
		Sys->stage_clr_flag |= em->pl_flag ;
		Sys->entry_flag &= ~w->pl_flag ;
		return ;
	}
#endif
	if( Sys->battle_type == BATTLE_SINGLE ){
		if( em->round_win_cnt == Sys->round_mode ){
			Sys->stage_clr_flag |= em->pl_flag ;
			Sys->entry_flag &= ~w->pl_flag ;
			complete_check( em ) ;
		}
	} else if( w->team_no == w->team_cnt - 1 ){
		Sys->stage_clr_flag |= em->pl_flag ;
		Sys->entry_flag &= ~w->pl_flag ;
		complete_check( em ) ;
	} else {
		w->team_no ++ ;
		w->load_pl_type = w->team_pl_type[w->team_order[w->team_no]] ;
		w->load_color = w->team_color[w->team_order[w->team_no]] ;
		w->load_dm_rate = w->team_ratio[w->team_order[w->team_no]] ;
	}
}

/* a round won in a single match */
static void round_win_cnt_up( PLAYER_WORK *w )
{
#ifdef CVS2_REV2
	if( Sys->battle_type == BATTLE_SINGLE ){
#else
	if( Sys->round_mode ){
#endif
		w->round_win_cnt ++ ;
		if( w->round_win_cnt > Sys->round_mode ) w->round_win_cnt = Sys->round_mode + 1 ;
	}
}

/* a match won without a member lost, or in a single match's last round */
static void complete_check( PLAYER_WORK *w )
{
#ifdef CVS2_REV2
	if( Sys->battle_type != BATTLE_SINGLE ){
#else
	if( !Sys->round_mode ){
#endif
		if( !w->team_no ){
			Sys->complete_flag = 1 ;
			Sys->complete_cnt ++ ;
		}
	} else if( Sys->round == Sys->round_mode - 1 ){
		Sys->complete_flag = 1 ;
		Sys->complete_cnt ++ ;
	}
}

/* back to the title */
void ToSelect( void )
{
	Sys->r_no_2 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
	Sys->entry_flag = 0 ;
	Sys->player_flag = 3 ;
	Sys->sanka_flag = 3 ;
}

/* the test menu */
void ToFileSelect( void )
{
#ifdef TARGET_DC
	rp_from_end = 0 ;
#endif
	Sys->game_status = PLAY_TEST ;
	Sys->r_no_0 = 3 ;
#ifdef CVS2_REV2
	Sys->r_no_1 = 7 ;
#else
	Sys->r_no_1 = 6 ;
#endif
	Sys->r_no_2 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
}

#ifdef CVS2_REV2
/* the replay mode's list, coming back to the replay's end after (on the US disc, the test menu again) */
void ToFileSelect2( void )
{
#ifdef TARGET_DC
	rp_from_end = 1 ;
#endif
	Sys->game_status = PLAY_TEST ;
	Sys->r_no_0 = 3 ;
	Sys->r_no_1 = 7 ;
	Sys->r_no_2 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
}
#endif

/* the game over; on the Dreamcast, a replay's end */
void ToReplayResult( void )
{
	Sys->r_no_5 = Sys->r_no_6 = Sys->r_no_7 = 0 ;
	Sys->cnt_7 = 0 ;
	Sys->score_wait = 0 ;
#ifdef TARGET_DC
	Replay_stop() ;
#endif
	Sys->r_no_3 = 8 ;
	Sys->r_no_4 = 0 ;
}

/* the game speed: an extra frame every turbo_cnt2 */
void turbo_init( void )
{
	Sys->turbo_flag = 0 ;
	Sys->first_flag = 1 ;
	Sys->turbo_cnt2 = 0 ;
	if( Sys->turbo_speed ) Sys->turbo_cnt2 = 9 - Sys->turbo_speed ;
	Sys->turbo_count = Sys->turbo_cnt2 ;
}

static void turbo_check( void )
{
	Sys->turbo_flag = 0 ;
	Sys->first_flag = 1 ;
	if( Sys->turbo_speed && -- Sys->turbo_count == 0 ){
		Sys->turbo_count = Sys->turbo_cnt2 ;
		Sys->turbo_flag = 1 ;
		Sys->first_flag = 0 ;
	}
}

/*==============================================================*/
/*			The computer's team against a side, by the side's	*/
/*			wins: the stage, the groove, the members, their		*/
/*			ratios and colours									*/
/*==============================================================*/
void next_stage_set( PLAYER_WORK *pl )
{
	static Sint8 ratio_tbl[18] = {	/* the ratios less one, three to a team: of three members, then of two */
		1, 0, 0,	0, 1, 0,	0, 0, 1,
		1, 1, -1,	2, 0, -1,	0, 2, -1,
	} ;
	PLAYER_WORK *em ;
	int i, n, pl_stage, rnd ;

#ifdef TARGET_DC
	/* survival's next fighter, and training's stage */
	if( Sys->cs_mode_flag == HOME_SURVIVAL ){
		suv_stage_set( pl ) ;
		return ;
	}
	if( Sys->cs_mode_flag == HOME_TRAINING ){
		stage_type = 10 ;
		return ;
	}
#endif
	if( ( Sys->r_no_1 != 1 || Sys->r_no_2 != 1 ) && pl->pl_enemy_flag ) return ;
	em = pl->vs_player ;
	if( 0 ) em = pl->vs_player ;	/* left out of the build */
	i = 0 ;
	n = 0 ;
	rnd = Rnd() % 3 ;
	pl_stage = pl->my_stage_num ;
	CpuHereCheck( pl ) ;
	if( Sys->cpu_here_flag ) return ;
	if( pl_stage < 5 ){
		stage_type = stage_tbl[pl->stage_tbl_type * 5 + pl_stage] ;
		if( !pl->code_flag ) em->groove = com_groove[pl->pl_id][pl_stage] ;
		else em->groove = com_code_groove[pl->pl_id][pl_stage] ;
#ifdef CVS2_REV2
		em->snk_groove = player_face_type_check( em->pl_id, em->groove ) ;
#else
		em->snk_groove = player_face_type_check( em->groove ) ;
#endif
		for( i = 0 ; i < 3 ; i ++ ){
			if( !pl->code_flag ) em->team_pl_type[i] = com_team[pl->pl_id][pl_stage * 3 + i] ;
			else em->team_pl_type[i] = com_code_team[pl->pl_id][pl_stage * 3 + i] ;
			em->team_order[i] = i ;
			em->team_color[i] = 0 ;
			if( em->team_pl_type[i] != -1 ) n ++ ;
		}
		em->team_cnt = n ;
		for( i = 0 ; i < 3 ; i ++ ){
			switch( n ){
			case 3 :
				em->team_ratio[i] = ratio_tbl[rnd * 3 + i] ;
				break ;
			case 2 :
				em->team_ratio[i] = ratio_tbl[( rnd + 3 ) * 3 + i] ;
				break ;
			case 1 :
			default :
				if( !i ) em->team_ratio[i] = 3 ;
				else em->team_ratio[i] = -1 ;
				break ;
			}
			if( Sys->battle_type ) em->team_ratio[i] = 1 ;
			em->team_color[i] = Pl_color_set( em->pl_id, i ) ;
		}
		if( !pl->code_flag ){
			if( pl_stage == 4 && !( pl->pl_demo_bit & 4 ) && ( !( pl->pl_demo_bit & 1 ) || pl->pl_demo_bit & 64 ) ){
				pl->pl_demo_bit |= 4 ;
				Sys->talk_req = 1 ;
			}
		} else if( Sys->battle_type == BATTLE_3ON3 ){
			if( pl_stage == 4 ) stage_type = 9 ;
			else stage_type = 8 ;
		} else if( em->team_pl_type[0] == PL_SHIN_GOUKI || em->team_pl_type[0] == PL_GOD_RUGAL ){
			stage_type = 9 ;
		} else {
			stage_type = 8 ;
		}
	} else {
		BossBattleSet( pl ) ;
	}
}

#ifdef CVS2_REV2
/* the last boss no longer chosen straight away */
static void easy_boss_sel( void )
{
	Sys->boss_set_flag = 0 ;
}
#endif

/* 1 for the S, N and K grooves, and in the second version for a side's edited one like them */
#ifdef CVS2_REV2
int player_face_type_check( int side, int groove )
#else
int player_face_type_check( int groove )
#endif
{
	switch( groove ){
	case 0 :
	case 1 :
	case 2 :
		return 0 ;
	case 3 :
	case 4 :
	case 5 :
		return 1 ;
	case 6 :
	case 7 :
#ifdef CVS2_REV2
		if( Sys->ed_gauge[side][groove - 6] >= 3 && Sys->ed_gauge[side][groove - 6] <= 5 ) return 1 ;
#endif
		return 0 ;
	}
	return 0 ;
}

/*==============================================================*/
/*			The versus screen's order of the members, picked	*/
/*			by each side										*/
/*==============================================================*/
static void oder_select( void )
{
	Sys->cnt_7 = 0 ;
	switch( Sys->r_no_5 ){
	case 0 :
		oder_sel_sub( &player_work[0] ) ;
		oder_sel_sub( &player_work[1] ) ;
		if( Sys->r_no_6 == 3 ){
			Sys->cnt_5 = 60 ;
			Sys->r_no_5 ++ ;
		}
		break ;
	case 1 :
		if( -- Sys->cnt_5 < 0 ) Sys->r_no_4 ++ ;
		break ;
	}
}

/* a side's order: a member a key, start or the time for the rest in turn */
#ifdef TARGET_US
static void oder_sel_sub( register PLAYER_WORK *w )	/* w held in a register, as the US build has it */
#else
static void oder_sel_sub( PLAYER_WORK *w )
#endif
{
	Sint8 no, i, j ;

	switch( ORDER_WK( w )->step ){
	case 0 :
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_REPLAY ){	/* the team keeps its last order */
			if( Sys->back_load_flag ) load_req_player( w, w->team_pl_type[w->team_order[0]], 0 ) ;
			Sys->r_no_6 |= 1 << w->pl_id ;
			ORDER_WK( w )->step = 3 ;
			goto order_end ;
		} else
#endif
		{
			ORDER_WK( w )->step ++ ;
			ORDER_WK( w )->timer2 = 180 ;
			w->team_order[0] = 0 ;
			ORDER_WK( w )->member[0] = 0 ;
			w->team_order[1] = 1 ;
			ORDER_WK( w )->member[1] = 1 ;
			ORDER_WK( w )->member[2] = w->team_order[2] = 2 ;
			ORDER_WK( w )->cnt = 0 ;
			ORDER_WK( w )->num = w->team_cnt ;
#ifdef TARGET_DC
			{
				int mode = Sys->cs_mode_flag ;

				if( ( !mode && Sys->battle_type == BATTLE_SINGLE ) || ( mode == HOME_VERSUS && Sys->battle_type == BATTLE_SINGLE ) || mode == HOME_TRAINING ){
					if( Sys->back_load_flag ) load_req_player( w, w->team_pl_type[0], 0 ) ;
					goto order_end ;
				}
			}
			if( !( Sys->entry_flag & ( 1 << w->pl_id ) ) || w->team_cnt == 1 || ( Sys->cs_mode_flag == HOME_VERSUS && w->pl_enemy_flag ) ){
#elif defined( CVS2_REV2 )
			if( Sys->battle_type == BATTLE_SINGLE ){
				if( Sys->back_load_flag ) load_req_player( w, w->team_pl_type[0], 0 ) ;
				goto order_end ;
			}
			if( !( Sys->entry_flag & ( 1 << w->pl_id ) ) || w->team_cnt == 1 ){
#else
			if( Sys->battle_type == BATTLE_SINGLE ) goto order_end ;
			if( !( Sys->entry_flag & ( 1 << w->pl_id ) ) || w->team_cnt == 1 ){
#endif
				Sys->cnt_7 |= 1 << w->pl_id ;
				Dm03_set10( w ) ;
				CpSnd_cm_sd_Req( w->pl_id + 120, 8 ) ;
#ifdef CVS2_REV2
				if( Sys->back_load_flag ) load_req_player( w, w->team_pl_type[0], 0 ) ;
#endif
				goto order_end ;
			}
		}
		break ;
	case 1 :
		if( w->sys_sw_buff->on & KEY_START ){	/* start: the rest in the order they are */
			Sys->cnt_7 |= 1 << w->pl_id ;
			Dm03_set10( w ) ;
			CpSnd_cm_sd_Req( w->pl_id + 120, 8 ) ;
#ifdef CVS2_REV2
			if( Sys->back_load_flag ){
				if( !ORDER_WK( w )->cnt ) load_req_player( w, w->team_pl_type[0], 0 ) ;
			}
#endif
			goto order_end ;
		}
		if( -- ORDER_WK( w )->timer2 < 0 || ORDER_WK( w )->cnt == ORDER_WK( w )->num ) goto order_load ;
#ifdef TARGET_DC
		no = oder_shot_ck( w ) ;	/* the two programs' sources spell this test apart */
		if( no < 0 ) break ;
#else
		if( ( no = oder_shot_ck( w ) ) < 0 ) break ;
#endif
		else if( ORDER_WK( w )->member[no] < 0 ) break ;
		CpSnd_cm_sd_Req( w->pl_id + 120, 8 ) ;
		Dm03_set10( w ) ;
		ORDER_WK( w )->step ++ ;
		ORDER_WK( w )->timer = 16 ;
		Sys->cnt_7 |= 1 << w->pl_id ;
#ifdef CVS2_REV2
		if( Sys->back_load_flag && !ORDER_WK( w )->cnt ) load_req_player( w, w->team_pl_type[no], 0 ) ;	/* the first one's data */
#endif
		ORDER_WK( w )->order[ORDER_WK( w )->cnt] = no ;
		ORDER_WK( w )->member[no] = -1 ;
		ORDER_WK( w )->cnt ++ ;
		if( ORDER_WK( w )->cnt + 1 == ORDER_WK( w )->num ){
			j = 0 ;
			for( i = 0 ; i < ORDER_WK( w )->num ; i ++ ){
				if( ORDER_WK( w )->member[i] < 0 ) continue ;
				ORDER_WK( w )->order[ORDER_WK( w )->cnt + j ++] = ORDER_WK( w )->member[i] ;
			}
			for( i = 0 ; i < ORDER_WK( w )->num ; i ++ ) w->team_order[i] = ORDER_WK( w )->order[i] ;
			Sys->r_no_6 |= 1 << w->pl_id ;
			ORDER_WK( w )->step = 3 ;
		}
		break ;
	order_load :
#ifdef CVS2_REV2
		if( Sys->back_load_flag && ORDER_WK( w )->timer2 < 0 && !ORDER_WK( w )->cnt ) load_req_player( w, w->team_pl_type[0], 0 ) ;
#endif
	order_end :
		j = 0 ;
		for( i = 0 ; i < ORDER_WK( w )->num ; i ++ ){
			if( ORDER_WK( w )->member[i] < 0 ) continue ;
			ORDER_WK( w )->order[ORDER_WK( w )->cnt + j ++] = ORDER_WK( w )->member[i] ;
		}
		for( i = 0 ; i < ORDER_WK( w )->num ; i ++ ) w->team_order[i] = ORDER_WK( w )->order[i] ;
		Sys->r_no_6 |= 1 << w->pl_id ;
		ORDER_WK( w )->step = 3 ;
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_NETWORK ) com_load_set( 1 ) ;
#endif
		break ;
	case 2 :
		if( -- ORDER_WK( w )->timer < 0 ){
			ORDER_WK( w )->step = 1 ;
			ORDER_WK( w )->timer = 0 ;
		}
		break ;
	case 3 :
		break ;
	}
}

/* the member a side's buttons pick, -1 none */
static Sint8 oder_shot_ck( PLAYER_WORK *w )
{
	Sint8 no = -1 ;

	if( w->pl_enemy_flag ) return -1 ;
	if( ( w->sys_sw_buff->new & ( KEY_LP | KEY_LK ) ) == ( KEY_LP | KEY_LK ) ) no = 0 ;
	else if( ( w->sys_sw_buff->new & ( KEY_MP | KEY_MK ) ) == ( KEY_MP | KEY_MK ) ) no = 1 ;
	else if( ( w->sys_sw_buff->new & ( KEY_HP | KEY_HK ) ) == ( KEY_HP | KEY_HK ) && w->team_cnt == 3 ) no = 2 ;
	return no ;
}

/* a member's colour: the first not worn by the same character already */
Sint8 Pl_color_set( int side, int no )
{
	int chr, col ;

	if( ( chr = player_work[side].team_pl_type[no] ) == -1 ) return 0 ;
	col = 0 ;
	while( pl_color_ck( side, no, chr, col ) ){
		col ++ ;
		if( Sys->entry_flag & ( 1 << side ) ) col %= 9 ;
		else col &= 7 ;
	}
	return col ;
}

/* 0xff when a member before, or the other side's, is chr in col */
static Uint8 pl_color_ck( int side, int no, int chr, int col )
{
	Sint8 *type, *color ;
	int i, other ;

	i = 0 ;
	other = side ^ 1 ;
	color = &player_work[side].team_color[0] ;
	type = &player_work[side].team_pl_type[0] ;
	for( ; i < no ; i ++ ){
		if( *type == chr && *color == col ) return 0xff ;
		color ++ ;
		type = type + 1 ;	/* type stepped as a sum */
	}
	color = &player_work[other].team_color[0] ;
	type = &player_work[other].team_pl_type[0] ;
	for( i = 0 ; i < 3 ; i ++ ){
		if( *type == chr && *color == col ) return 0xff ;
		color ++ ;
		type = type + 1 ;
	}
	return 0 ;
}

/****************************************************************/
/*			A frame of the fight, for other scenes				*/
/****************************************************************/
void PlDemoMove( void )
{
	nando_move() ;
	game_move_sub() ;
	game_sort_sub() ;
	GameTransSet( game_disp ) ;
}

/* the ending next, and its kind by the boss beaten */
static void ending_set( void )
{
	PLAYER_WORK *em ;

#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_SURVIVAL ){
		Sys->r_no_2 = 2 ;
		Sys->r_no_3 = 3 ;
		Sys->r_no_4 = 0 ;
		Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
		return ;
	}
#endif
	Sys->r_no_2 = 4 ;
	Sys->r_no_3 = Sys->r_no_4 = 0 ;
	Sys->win_player = Sys->stage_clr_flag & 1 ? 0 : 1 ;
	Sys->ending_type = 0 ;
	Sys->end_pl_id = Sys->win_player ;
	em = player_work[Sys->win_player].vs_player ;
	if( player_work[Sys->win_player].pl_demo_bit & 2 ){
		switch( em->team_pl_type[0] ){
#ifdef TARGET_DC
		/* the secrets the ending opens */
		case PL_AKUMA :
			Sys->ending_type = 1 ;
			if( !CS_Option_Work.secret_flag ){
				Sys->new_open |= 1 ;
				if( CS_Option_Work.point_free ) Sys->new_open |= 16 ;
			}
			break ;
		case PL_RUGAL :
			Sys->ending_type = 2 ;
			if( !CS_Option_Work.secret_flag ){
				Sys->new_open |= 1 ;
				if( CS_Option_Work.point_free ) Sys->new_open |= 16 ;
			}
			break ;
		case PL_SHIN_GOUKI :
			Sys->ending_type = 3 ;
			if( !SEL_BIT( Sys->use_player, PL_SHIN_GOUKI ) ) Sys->new_open |= 2 ;
			if( !CS_Option_Work.code_open ){
				if( SEL_BIT( Sys->use_player, PL_GOD_RUGAL ) ) Sys->new_open |= 4 ;
			}
			Sys->last_enemy = PL_SHIN_GOUKI ;
			break ;
		case PL_GOD_RUGAL :
			Sys->ending_type = 4 ;
			if( !SEL_BIT( Sys->use_player, PL_GOD_RUGAL ) ) Sys->new_open |= 2 ;
			if( !CS_Option_Work.code_open ){
				if( SEL_BIT( Sys->use_player, PL_SHIN_GOUKI ) ) Sys->new_open |= 4 ;
			}
			Sys->last_enemy = PL_GOD_RUGAL ;
			break ;
#else
		case PL_AKUMA :
			Sys->ending_type = 1 ;
			break ;
		case PL_RUGAL :
			Sys->ending_type = 2 ;
			break ;
		case PL_SHIN_GOUKI :
			Sys->ending_type = 3 ;
			break ;
		case PL_GOD_RUGAL :
			Sys->ending_type = 4 ;
			break ;
#endif
		}
	}
}

/* the member fighting now's palette line and colour's name */
#ifdef TARGET_DC
/* survival's time so far, in minutes, seconds and hundredths, on the side that plays */
static void suv_disp_timer( void )
{
	char buff[16] ;
	int min, sec, usec, tm ;

	if( Sys->cs_mode_flag != HOME_SURVIVAL ) return ;
	if( screen_fade_ck() ) return ;
	if( Sys->r_no_4 == 7 || ( Sys->r_no_4 == 6 && Sys->r_no_5 == 7 ) ) return ;
	tm = Sys->game_play_time ;
	min = tm / 3600 ;
	sec = ( tm - min * 3600 ) / 60 ;
	usec = ( tm - min * 3600 - sec * 60 ) / 60.0f * 100.0f ;
	if( min > 99 ){
		min = 99 ;
		sec = 59 ;
		usec = min ;
	}
	sprintf( buff, "%02d'%02d\"%02d", min, sec, usec ) ;
	if( Sys->player_flag == 1 ) GTrPrint( 440, 404, 9, "%s", buff ) ;
	else GTrPrint( 64, 404, 9, "%s", buff ) ;
}
#endif

#ifdef TARGET_DC
static void edit_player_set( PLAYER_WORK *pl_w )
{
	void *pal ;
	Sint8 *name ;
	int chr, no ;

	chr = pl_w->team_pl_type[pl_w->team_order[pl_w->team_no]] ;
	if( pl_w->pl_color <= 7 ) return ;
	switch( Sys->cs_mode_flag ){
	case HOME_GROOVE_EDIT :
	case HOME_COLOR_EDIT :
	case HOME_OPTION :
		return ;
	case HOME_ARCADE :
	case HOME_SURVIVAL :
	case HOME_VERSUS :
	case HOME_TRAINING :
		pal = EditColor[chr] ;
		name = PlayerName[chr] ;
		break ;
	case HOME_NETWORK :
		/* the other side's colours come over the line */
		if( USER_PL_ID == pl_w->pl_id ){
			pal = EditColor[chr] ;
			name = PlayerName[chr] ;
		} else {
			pal = member_col[pl_w->team_order[pl_w->team_no] + pl_w->pl_id * 3] ;
			if( net_no_outside ) name = PlayerName[chr] ;
			else name = CS_net_vsconf->name[chr] ;
		}
		break ;
	case HOME_REPLAY :
		/* the replay keeps each member's; no is its place in the file */
		pal = &ReplayWork.pal[( no = pl_w->pl_id * 3 + pl_w->team_order[pl_w->team_no] ) * 32] ;
		name = ReplayWork.edit_name[no] ;
		break ;
	}
	memcpy( Sys->edit_pal[pl_w->pl_id], pal, sizeof( Sys->edit_pal[pl_w->pl_id] ) ) ;
	memcpy( Sys->col_name[pl_w->pl_id], name, 8 ) ;
}
#else
static void edit_player_set( PLAYER_WORK *pl_w )
{
	int chr ;

	chr = pl_w->team_pl_type[pl_w->team_order[pl_w->team_no]] ;
	memcpy( Sys->edit_pal[pl_w->pl_id], EditColor[chr], sizeof( Sys->edit_pal[pl_w->pl_id] ) ) ;
	memcpy( Sys->col_name[pl_w->pl_id], PlayerName[chr], 8 ) ;
}
#endif

#ifdef TARGET_DC
/* the training's gauge filled a little, after a pause once used */
static void pl_gauge_recover( int side )
{
	PLAYER_WORK *w ;

	w = &player_work[side] ;
	if( w->super_rcv_time ){
		w->super_rcv_time -- ;
	} else {
		super_calc( w, 1 ) ;
		if( !w->power_up_flag ) sp_gauge_up( w ) ;
	}
}

/* the training's gauge setting, each frame: 2 refilled, 3 kept full by the groove */
static void training_check( void )
{
	PLAYER_WORK *w ;
	int id ;

	for( id = 0 ; id < 2 ; id ++ ){
		if( Sys->super_type[id] == 2 && !Sys->akebono_timer && !( player_work[0].pl_special_req | player_work[1].pl_special_req ) ){
			pl_gauge_recover( id ) ;
		} else {
			if( Sys->super_type[id] == 3 ){
				w = &player_work[id] ;
				switch( w->gauge_type ){
				case 0 :
					super_calc( w, 168 ) ;
					break ;
				case 1 :
					if( w->routine_1 || w->routine_2 != 8 ){
						super_calc( w, 144 ) ;
						if( w->oricom_flag > 1 ){
							w->oricom_flag = w->sp_gauge ;
							w->oricom_timer = 3 ;
						}
					}
					break ;
				case 2 :
					super_calc( w, 192 ) ;
					break ;
				case 3 :
					if( w->damage_new >= 0 && w->sp_gauge != 100 ){
						super_calc( w, 100 ) ;
						sp_gauge_up( w ) ;
					}
					break ;
				case 4 :
					if( w->power_up_flag == 0 ){
						super_calc( w, 216 ) ;
					} else if( w->sp_gauge < 216 ){
						w->sp_gauge = 216 ;
						pl_gauge_max_sd( w ) ;
						pl_n_stock_sd( w ) ;
					}
					break ;
				case 5 :
					if( w->damage_new >= 0 && w->sp_gauge != 72 ){
						super_calc( w, 72 ) ;
						sp_gauge_up( w ) ;
					}
					break ;
				case -1 :
					break ;
				}
			}
			player_work[id].super_rcv_time = 0 ;
		}
	}
}
#endif
