/* Task 2, the game: its set-up and its scenes, and the computer's teams. */
#include "work.h"
#include "o_sub1.h"
#include "scr.h"
#include "key.h"

extern void *memset( void *s, int c, unsigned long n ) ;
#ifdef TARGET_DC
extern int CS_SoftResetCheck( int game ) ;
extern void CS_PauseInit( void ) ;
extern void EasySelectMainMove( void ) ;	/* the home modes' select */
extern void Replay_play_set( void ) ;	/* the match's settings from the replay's */
#endif

static void game_root_init( void ) ;
static void game_root_main( void ) ;
static void initialize( void ) ;
static void select_main( void ) ;
static void game_main( void ) ;
static void continue_main( void ) ;
static void game_over_main( void ) ;
static void ending_main( void ) ;
static void game_exit( void ) ;
static void make_enemy_tbl( void ) ;
static void make_enemy_tbl_sub( PLAYER_WORK *pl ) ;
static Sint8 same_em_check( Sint8 no, Sint8 side, Sint8 kind ) ;

/****************************************************************/
/*			Task 2: the game									*/
/****************************************************************/
void MainGame( void )
{
	static void ( *main_game_jmp[] )( void ) = {
		game_root_init,
		game_root_main,
	} ;

	PlOverMove() ;
#ifdef TARGET_DC
	if( !CS_Pause_Work.pause_flag ) sw_set() ;
	if( !CS_SoftResetCheck( 1 ) ) main_game_jmp[Sys->r_no_1]() ;
#else
	sw_set() ;
	main_game_jmp[Sys->r_no_1]() ;
	test_sw_ck() ;
#endif
}

/*==============================================================*/
/*			The game's set-up									*/
/*==============================================================*/
static void game_root_init( void )
{
	int i ;

#ifdef TARGET_DC
	CS_ResetStop = 0 ;
#endif
	Sys->r_no_1 ++ ;
	Sys->no_attend_flag = 1 ;
	Sys->demo_init_load = 0 ;
	load_init() ;
	memset( &SystemWork.stage, 0, SYS_HALF ) ;
	Work_init_all() ;
	Sys->pit_y = 8 ;
#ifdef TARGET_DC
	if( Sys->monitor_type == 1 ) Sys->pit_y = 20 ;
#endif
	Sys->sanka_flag = Sys->player_flag ;
	Sys->demo_loop_cnt = 0 ;
	Sys->demo_rank_type = 0 ;
#ifdef CVS2_REV2
	Sys->demo_rank_cnt = 0 ;
#endif
	CS_GameConfigSet() ;
	Palette_Init() ;
	Texture_Init() ;
	bg_set( 0 ) ;
	sdStreamStopN() ;
#ifdef CVS2_REV2
	sound_all_off() ;
#endif
	Player_work_init( 0 ) ;
	Player_work_init( 1 ) ;
	if( Sys->player_flag & 1 ) BossModeCk( &player_work[0] ) ;
	if( Sys->player_flag & 2 ) BossModeCk( &player_work[1] ) ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_TRAINING ) Sys->training = 1 ;
#endif
	for( i = 0 ; i < 2 ; i ++ ){
		player_work[i].stage_tbl_type = Rnd() & 7 ;
		player_work[i].mode_tbl_type = Rnd() & 7 ;
		player_work[i].cpu_tbl_type = Rnd() & 7 ;
		if( Sys->player_flag & ( 1 << i ) ) to_game_init( &player_work[i] ) ;
	}
	make_enemy_tbl() ;
	nando_init() ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag != HOME_ARCADE ) Sys->easy_sel_flag = 1 ;
#endif
}

/*==============================================================*/
/*			The game's scenes									*/
/*==============================================================*/
static void game_root_main( void )
{
	static void ( *gm_root_m_jmp[] )( void ) = {
		initialize,
		select_main,
		game_main,
		continue_main,
		ending_main,
		game_over_main,
		game_exit,
	} ;

	gm_root_m_jmp[Sys->r_no_2]() ;
}

/*==============================================================*/
static void initialize( void )
{
	Sys->r_no_2 = 1 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
	Sys->no_attend_flag = 1 ;
	Sys->name_entry_off = 0 ;
	Sys->slow_busy_flag = 0 ;
	Sys->akebono_timer = 0 ;
	Sys->here_busy_flag = 0 ;
	Sys->here_r_no = 0 ;
	Sys->game_play_time = 0 ;
	Sys->cpu_here_flag = 0 ;
	Sys->boss_mode_flag = 0 ;
	stage_type = 0 ;
	player_work[0].team_order[0] = 0 ;
	player_work[0].team_order[1] = 1 ;
	player_work[0].team_order[2] = 2 ;
	player_work[0].team_order[3] = -1 ;
	player_work[1].team_order[0] = 0 ;
	player_work[1].team_order[1] = 1 ;
	player_work[1].team_order[2] = 2 ;
	player_work[1].team_order[3] = -1 ;
#ifdef CVS2_REV2
	Work_init_all() ;
#endif
	Palette_Init() ;
	Texture_Init() ;
#ifdef TARGET_DC
	Sys->pause_disable = 0 ;
	if( Sys->cs_mode_flag == HOME_NETWORK ) Sys->pause_disable = 1 ;
	CS_PauseInit() ;
	if( Sys->cs_mode_flag == HOME_TRAINING ) stage_type = 10 ;
	if( Sys->cs_mode_flag == HOME_REPLAY ){
		/* a replay: straight to the fight, with its sides and settings */
		Sys->r_no_2 = 2 ;
		Replay_play_set() ;
		Sys->no_attend_flag = 1 ;
		player_work[0].pl_id = 0 ;
		player_work[0].pl_flag = 1 ;
		player_work[1].pl_id = 1 ;
		player_work[1].pl_flag = 2 ;
		Sys->sanka_flag = 0 ;
		scene_file_load( SCENE_STAGE ) ;
		scene_file_load( SCENE_EFFECT ) ;
		scene_file_load( SCENE_FIGHT_1 ) ;
		scene_file_load( SCENE_FIGHT_2 ) ;
		scene_file_load( SCENE_VS ) ;
		load_player_face( 3 ) ;
	}
	if( Sys->cs_mode_flag == HOME_ARCADE ) Sys->nando1 = Sys->nando0 ;
#else
	Sys->nando1 = Sys->nando0 ;
#endif
	nando_init() ;
	bg_set( 0 ) ;
}

/*==============================================================*/
static void select_main( void )
{
#ifdef TARGET_DC
	if( Sys->easy_sel_flag ) EasySelectMainMove() ;
	else SelectMainMove() ;
#else
	SelectMainMove() ;
#endif
}

/*==============================================================*/
static void game_main( void )
{
	GameMainMove() ;
}

/*==============================================================*/
static void continue_main( void )
{
	ContinueMainMove() ;
}

/*==============================================================*/
static void game_over_main( void )
{
	GameoverMainMove() ;
}

/*==============================================================*/
static void ending_main( void )
{
	EndingMainMove() ;
}

/*==============================================================*/
/*			Back to the attract									*/
/*==============================================================*/
static void game_exit( void )
{
	Sys->game_status = PLAY_DEMO ;
	Sys->r_no_0 = 1 ;
	Sys->r_no_1 = 0 ;
	Sys->r_no_2 = 0 ;
	Sys->r_no_3 = 0 ;
	Sys->r_no_4 = 0 ;
	Sys->r_no_5 = 0 ;
	Sys->r_no_6 = 0 ;
	Sys->r_no_7 = 0 ;
	Sys->cnt_0 = 0 ;
	Sys->cnt_1 = 0 ;
	Sys->cnt_2 = 0 ;
	Sys->cnt_3 = 0 ;
#ifdef CVS2_REV2
	Sys->demo_init_load = 0 ;
#endif
	Work_init_all() ;
	bg_set( 0 ) ;
}

/*==============================================================*/
/*			The computer's teams for both sides					*/
/*==============================================================*/
static void make_enemy_tbl( void )
{
	make_enemy_tbl_sub( &player_work[0] ) ;
	make_enemy_tbl_sub( &player_work[1] ) ;
}

/*==============================================================*/
/*			A side's computer teams: the members of each, 64	*/
/*			for one still to pick, and their grooves			*/
/*==============================================================*/
static void make_enemy_tbl_sub( PLAYER_WORK *pl )
{
	/* the characters the computer's teams are drawn from: members, and the last of a team */
	static Sint8 com_member_tbl[40] = {
		0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0b, 0x0c, 0x0e, 0x10, 0x11, 0x12,
		0x13, 0x14, 0x15, 0x17, 0x18, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25,
		0x26, 0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2f,
	} ;
	static Sint8 com_boss_tbl[40] = {
		0x0f, 0x1f, 0x0d, 0x19, 0x16, 0x0a, 0x2d, 0x2e, 0x0f, 0x19, 0x16, 0x0a, 0x2d, 0x16, 0x0a, 0x2d,
		0x1f, 0x0d, 0x0a, 0x16, 0x2e, 0x0a, 0x16, 0x2e, 0x0d, 0x19, 0x1f, 0x0a, 0x2d, 0x1f, 0x0a, 0x2d,
		0x19, 0x0f, 0x0a, 0x16, 0x2e, 0x0a, 0x16, 0x2e,
	} ;

	int i, j ;
	int no ;

	for( i = 0 ; i < 15 ; i ++ ){
		com_team[pl->pl_id][i] = com_team_tbl[pl->cpu_tbl_type * 15 + i] ;
		com_code_team[pl->pl_id][i] = com_team_tbl[pl->cpu_tbl_type * 15 + i] ;
	}
	if( Sys->battle_type == BATTLE_3ON3 ){
		for( i = 0 ; i < 15 ; i ++ ) com_code_team[pl->pl_id][i] = 64 ;
		for( i = 0 ; i < 5 ; i ++ ){
			for( j = 0 ; j < 3 ; j ++ ){
				if( com_code_team[pl->pl_id][i * 3 + j] != -1 ){
					if( j == 2 ){
						if( i == 4 ){
							no = ( pl->cpu_tbl_type & 1 ) ? PL_SHIN_GOUKI : PL_GOD_RUGAL ;
						}
						else no = com_boss_tbl[Rnd() % 6] ;
					}
					else no = com_member_tbl[Rnd() % 40] ;
					com_code_team[pl->pl_id][i * 3 + j] = no ;
				}
			}
		}
	}
	else {
		for( i = 0 ; i < 15 ; i ++ ){
			if( i % 3 ) com_code_team[pl->pl_id][i] = -1 ;
			else com_code_team[pl->pl_id][i] = 64 ;
		}
		com_code_team[pl->pl_id][12] = ( pl->cpu_tbl_type & 1 ) ? PL_GOD_RUGAL : PL_SHIN_GOUKI ;
		for( i = 0 ; i < 12 ; i ++ ){
			if( com_code_team[pl->pl_id][i] != -1 ){
				do {
					no = com_boss_tbl[Rnd() % 6] ;
				} while( ( no = same_em_check( no, pl->pl_id, 1 ) ) < 0 ) ;
				com_code_team[pl->pl_id][i] = no ;
			}
		}
	}
	if( Sys->battle_type == BATTLE_RATIO ){
		for( i = 0 ; i < 15 ; i ++ ){
			if( com_team[pl->pl_id][i] != -1 ) com_team[pl->pl_id][i] = 64 ;
		}
	}
	else if( Sys->battle_type == BATTLE_SINGLE ){
		for( i = 0 ; i < 15 ; i ++ ){
			if( i % 3 ) com_team[pl->pl_id][i] = -1 ;
			else com_team[pl->pl_id][i] = 64 ;
		}
	}
	else {
		for( i = 0 ; i < 15 ; i ++ ) com_team[pl->pl_id][i] = 64 ;
	}
	for( i = 0 ; i < 15 ; i ++ ){
		if( com_team[pl->pl_id][i] != -1 ){
			do {
				no = com_member_tbl[Rnd() % 40] ;
				no = same_em_check( no, pl->pl_id, 0 ) ;
			} while( no < 0 ) ;
			com_team[pl->pl_id][i] = no ;
		}
	}
	for( i = 0 ; i < 5 ; i ++ ) com_groove[pl->pl_id][i] = Rnd() % 6 ;
	for( i = 0 ; i < 5 ; i ++ ) com_code_groove[pl->pl_id][i] = Rnd() % 6 ;
}

/*==============================================================*/
/*			no, or -1 if a side's teams already have it			*/
/*==============================================================*/
static Sint8 same_em_check( Sint8 no, Sint8 side, Sint8 kind )
{
	int i ;

	for( i = 0 ; i < 15 ; i ++ ){
		if( !kind ){
			if( com_team[side][i] == no ) return -1 ;
		}
		else if( com_code_team[side][i] == no ) return -1 ;
	}
	return no ;
}

/****************************************************************/
/*			Medium punch and kick held alone as a side starts,	*/
/*			where Sys->pass_open is 3 (on the Dreamcast, light and	*/
/*			medium punch, where the secret is open, in the		*/
/*			arcade mode)										*/
/****************************************************************/
void BossModeCk( PLAYER_WORK *pl )
{
#ifdef HOST_PORT
	if( host_boss_rush ) pl->code_flag = 1 ;
#endif
#ifdef TARGET_DC
	if( OPTION_OPEN( code_open ) ){
		if( ( Psw[pl->pl_id].new & KEY_BUTTON ) == ( KEY_LP | KEY_MP ) ) pl->code_flag = 1 ;
	}
	if( Sys->cs_mode_flag != HOME_ARCADE ) pl->code_flag = 0 ;
#else
	if( Sys->pass_open == 3 ){
		if( ( Psw[pl->pl_id].new & KEY_BUTTON ) == ( KEY_MP | KEY_MK ) ) pl->code_flag = 1 ;
	}
#endif
}
