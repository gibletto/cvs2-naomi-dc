/* The computer's level of play: points, 0 to 255, that the human side earns as the fight goes on,
   by the time, the vitality and the moves it makes, and the level they give (Sys->nando). */
#include "work.h"
#include "o_sub1.h"
#include "cpu_level.h"

/* the 32 starts the computer's script picks from, by chance */
typedef struct {
	Sint8	no[32] ;	/* each start: 64, 0 or 32 */
} PICK_TBL ;

static Uint8 start_lv_tbl[8] = { 5, 7, 7, 9, 14, 19, 23, 31 } ;	/* the level to start at, by the difficulty */
static Uint8 start_lv_tbl1[8] = { 3, 4, 4, 4, 4, 4, 4, 5 } ;		/* not used */
static Uint8 start_lv_tbl2[8] = { 3, 4, 4, 4, 4, 4, 4, 5 } ;		/* not used */
static Sint16 cut_tbl[8] = { 12, 8, 7, 6, 4, 3, 2, 0 } ;		/* the points lost each round, by the difficulty */
static Sint16 cut_rand_tbl[32] = {
	8, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, -4, -4, -4, -4, -4, -4, -8, -8, -8, -8,
} ;
/* the level to start each round at, by the difficulty and the rounds won */
static Sint16 round_lv_tbl[8][6] = {
	{ 5, 6, 10, 11, 13, 16 }, { 7, 9, 12, 16, 17, 18 }, { 8, 10, 12, 16, 20, 24 }, { 9, 11, 16, 21, 23, 25 },
	{ 14, 16, 20, 26, 28, 30 }, { 19, 21, 25, 29, 31, 31 }, { 23, 25, 29, 30, 31, 31 }, { 31, 31, 31, 31, 31, 31 },
} ;
static Sint16 unused_tbl[16] = { 24, 32, 24, 16, 48, 32, 32, 16, 48, 64, 48, 48, 48, 48, 48, 48 } ;	/* not used */
static Sint16 cont_rand_tbl[32] = {
	8, 8, 8, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, -8, -8, -8, -8, -8, -8, -16, -16, -24,
} ;
/* the computer's picks of where its scripts start: of 32, how many at 0 and how many at 32 (the rest
   at 64), by the difficulty, the stage's look and the rounds won */
static Sint8 pick_tbl[8][4][12] = {
	{
		{ 32, 0, 32, 0, 32, 0, 32, 0, 32, 0, 32, 0 }, { 32, 0, 32, 0, 32, 0, 32, 0, 32, 0, 32, 0 },
		{ 32, 0, 32, 0, 31, 1, 32, 0, 29, 3, 32, 0 }, { 32, 0, 32, 0, 29, 3, 32, 0, 28, 4, 32, 0 },
	}, {
		{ 32, 0, 31, 1, 30, 2, 28, 4, 25, 6, 18, 11 }, { 31, 1, 30, 2, 29, 3, 27, 5, 25, 6, 16, 12 },
		{ 31, 1, 29, 3, 28, 4, 26, 6, 25, 6, 15, 13 }, { 31, 1, 28, 4, 26, 5, 25, 6, 25, 6, 14, 14 },
	}, {
		{ 32, 0, 31, 1, 28, 4, 20, 10, 25, 6, 18, 11 }, { 31, 1, 30, 2, 27, 5, 18, 11, 25, 6, 16, 12 },
		{ 31, 1, 29, 3, 26, 6, 17, 12, 25, 6, 15, 13 }, { 31, 1, 28, 4, 24, 7, 15, 13, 25, 6, 14, 14 },
	}, {
		{ 32, 0, 31, 1, 28, 4, 20, 10, 25, 6, 18, 11 }, { 31, 1, 30, 2, 27, 5, 18, 11, 25, 6, 16, 12 },
		{ 31, 1, 29, 3, 26, 6, 17, 12, 25, 6, 15, 13 }, { 31, 1, 28, 4, 24, 7, 15, 13, 25, 6, 14, 14 },
	}, {
		{ 30, 2, 29, 3, 27, 5, 20, 9, 25, 7, 18, 10 }, { 28, 3, 27, 4, 25, 6, 18, 10, 23, 8, 16, 11 },
		{ 26, 4, 25, 5, 23, 7, 16, 11, 21, 9, 14, 12 }, { 24, 5, 23, 6, 21, 8, 14, 12, 19, 10, 12, 13 },
	}, {
		{ 24, 5, 23, 6, 12, 13, 10, 14, 8, 15, 6, 16 }, { 22, 6, 21, 7, 10, 14, 8, 15, 6, 16, 4, 17 },
		{ 20, 7, 19, 8, 8, 15, 6, 16, 4, 17, 2, 18 }, { 18, 8, 17, 9, 6, 16, 4, 17, 2, 18, 0, 19 },
	}, {
		{ 0, 24, 0, 22, 0, 16, 0, 14, 0, 12, 0, 10 }, { 0, 23, 0, 21, 0, 15, 0, 13, 0, 11, 0, 9 },
		{ 0, 22, 0, 20, 0, 14, 0, 12, 0, 10, 0, 8 }, { 0, 21, 0, 19, 0, 13, 0, 11, 0, 9, 0, 7 },
	}, {
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
	},
} ;

static Sint16 lv_point ;	/* the points, 0 to 255: 8 to a level */
static Sint16 nando_timer ;	/* the frames to the next points for the time */
static Uint8 lv_hold ;		/* the rounds the points are kept for, after a continue */

#ifdef TARGET_DC
static Sint8 training_nando_check( void ) ;
#endif
static void nando_set_sub( void ) ;
static void stage_vs_nando( void ) ;
static void point_change( void ) ;
static void clr_nando( void ) ;
static void timer_nando( void ) ;
static void nando_limit( void ) ;
static void nando_em_set( void ) ;
static void nando_em_set_sub( PLAYER_WORK *w ) ;
static void nando_calc( Sint16 n ) ;
static void nando_cut( void ) ;
static Sint8 nando_check_ck( PLAYER_WORK *w ) ;
static void em_level_set( void ) ;
static void em_level_sub( PLAYER_WORK *w ) ;
static void oni_country( void ) ;

/*==============================================================*/
/*	The game's start: the level by the difficulty				*/
/*==============================================================*/
void nando_init( void )
{
	Sys->nando = start_lv_tbl[Sys->nando1] ;
	lv_point = Sys->nando << 3 ;
	nando_timer = 1920 ;
	lv_hold = 0 ;
}

#ifdef TARGET_DC
/* whether the points count, by the mode: in versus and replays both levels are a middle one */
static Sint8 training_nando_check( void )
{
	PLAYER_WORK *w ;

	if( Sys->cs_mode_flag == HOME_TRAINING ){
		if( Sys->vs_flag == 0 ) return 0 ;
		else {
			player_work[0].pl_nando = 16 ;
			player_work[1].pl_nando = 16 ;
			if( Sys->cs_player_flag == 1 ) w = &player_work[1] ;
			else w = &player_work[0] ;
			return w->pl_enemy_flag ;
		}
	} else if( Sys->cs_mode_flag == HOME_VERSUS || Sys->cs_mode_flag == HOME_REPLAY ){
		player_work[0].pl_nando = 16 ;
		player_work[1].pl_nando = 16 ;
		if( player_work[0].pl_enemy_flag || player_work[1].pl_enemy_flag ) return 1 ;
	} else {
		if( Sys->vs_flag == 0 ) return 1 ;
	}
	return 0 ;
}
#endif

static void nando_set_sub( void )
{
	nando_limit() ;
	nando_cut() ;
	point_change() ;
	nando_em_set() ;
}

/* a round's start */
void stage_nando( void )
{
#ifdef TARGET_DC
	if( training_nando_check() ) nando_set_sub() ;
	else stage_vs_nando() ;
#else
	if( Sys->vs_flag ) stage_vs_nando() ;
	else nando_set_sub() ;
#endif
}

/* the time's points started again; the human side's level a middle one */
void round_nando( void )
{
	nando_timer = 1920 ;
#ifdef TARGET_DC
	if( Sys->vs_flag ){
		if( training_nando_check() ) nando_set_sub() ;
		else stage_vs_nando() ;
	}
#else
	if( Sys->vs_flag ) stage_vs_nando() ;
#endif
	else if( player_work[0].pl_enemy_flag == 0 ) player_work[0].pl_nando = 16 ;
	else player_work[1].pl_nando = 16 ;
}

static void stage_vs_nando( void )
{
	player_work[0].pl_nando = 16 ;
	player_work[1].pl_nando = 16 ;
}

/* each frame of the fight */
void nando_move( void )
{
#ifdef TARGET_DC
	if( training_nando_check() == 0 ) return ;
#else
	if( Sys->vs_flag ) return ;
#endif
	em_level_set() ;
	timer_nando() ;
	nando_cut() ;
	point_change() ;
	nando_em_set() ;
}

static void point_change( void )
{
	Sys->nando = lv_point / 8 ;
}

static void clr_nando( void )
{
	lv_point -= cut_tbl[Sys->nando1] ;
	lv_point -= cut_rand_tbl[Rnd() & 31] ;
}

/* 8 points each 32 seconds, sooner with turbo */
static void timer_nando( void )
{
	nando_timer -- ;
	if( nando_timer <= 0 ){
		nando_timer = 1920 ;
		nando_calc( 8 ) ;
	}
}

static void nando_limit( void )
{
	Sint8 n ;
	Sint16 lv ;

	if( lv_hold ){
		lv_hold -- ;
	} else {
#ifdef TARGET_DC
		if( Sys->cs_mode_flag == HOME_SURVIVAL ){	/* survival: by the wins of ten */
			n = Sys->stage % 10 ;
			if( n <= 5 ){
				lv = round_lv_tbl[Sys->nando1][n] ;
				lv_point = lv << 3 ;
			}
		} else
#endif
		{
			n = Sys->stage ;
			if( n > 5 ) n = 5 ;
			lv = round_lv_tbl[Sys->nando1][n] ;
			lv_point = lv << 3 ;
		}
	}
}

static void nando_em_set( void )
{
	nando_em_set_sub( &player_work[0] ) ;
	nando_em_set_sub( &player_work[1] ) ;
}

/* the computer's side plays at the level */
static void nando_em_set_sub( PLAYER_WORK *w )
{
	if( w->pl_enemy_flag && w->be_flag ) w->pl_nando = Sys->nando ;
}

static void nando_calc( Sint16 n )
{
	lv_point += n ;
	nando_cut() ;
}

static void nando_cut( void )
{
	if( lv_point < 0 ) lv_point = 0 ;
	else if( lv_point >= 256 ) lv_point = 255 ;
}

/*==============================================================*/
/*	A continue: points lost by the continues, and by chance		*/
/*==============================================================*/
void cont_nando( PLAYER_WORK *w )
{
	if( !Sys->country_flag ){
		stage_nando() ;
		lv_hold = 1 ;
	}
	if( Rnd() & 1 ) lv_point -= w->cont_cnt * 48 ;
	else lv_point -= w->cont_cnt * 64 ;
	nando_calc( cont_rand_tbl[Rnd() & 31] ) ;
	nando_cut() ;
}

/*==============================================================*/
/*	A round won: points by the time left, by the vitality of	*/
/*	the human side, and by its winning								*/
/*==============================================================*/
void round_end_nando( void )
{
	PLAYER_WORK *w ;
	Sint16 work ;

#ifdef TARGET_DC
	if( training_nando_check() ){
#else
	if( Sys->vs_flag == 0 ){
#endif
		work = 16 ;
		if( Sys->round_timer0 < 80 ){
			work = 6 ;
			if( Sys->round_timer0 < 60 ){
				work = 4 ;
				if( Sys->round_timer0 < 40 ){
					work = 6 ;
					if( Sys->round_timer0 < 20 ) work = 10 ;
				}
			}
		}
		nando_calc( work ) ;
		if( !player_work[Sys->win_player].pl_enemy_flag ){
			w = &player_work[( Sys->win_player ^ 1 ) & 1] ;
			work = 16 ;
			if( w->damage_new < 11200 ){
				work = 10 ;
				if( w->damage_new < 8000 ){
					work = 8 ;
					if( w->damage_new < 4800 ){
						work = 0 ;
						if( w->damage_new < 1600 ) work = -8 ;
					}
				}
			}
			nando_calc( work ) ;
		}
		if( Sys->time_over_flag ){
			work = 2 ;
			if( player_work[Sys->win_player].pl_enemy_flag ) work = -8 ;
			nando_calc( work ) ;
		}
		clr_nando() ;
		nando_cut() ;
		point_change() ;
	}
}

/* no points for the computer's side */
static Sint8 nando_check_ck( PLAYER_WORK *w )
{
#ifdef TARGET_DC
	if( training_nando_check() == 0 ) return 1 ;
#endif
	if( Sys->vs_flag ) return 1 ;
	if( w->pl_enemy_flag ) return 1 ;
	return 0 ;
}

/*==============================================================*/
/*	The human side's points for its moves						*/
/*==============================================================*/
void nage_nando( PLAYER_WORK *w )
{
	if( nando_check_ck( w ) == 0 ) nando_calc( 1 ) ;
}

void special_nando( PLAYER_WORK *w )
{
	if( nando_check_ck( w ) == 0 ) nando_calc( 2 ) ;
}

void super_nando( PLAYER_WORK *w )
{
	w->pl_guard_req = 1 ;
	if( nando_check_ck( w ) == 0 ) nando_calc( w->atck_level + 3 ) ;
}

void atemi_nando( PLAYER_WORK *w )
{
	if( nando_check_ck( w ) == 0 ) nando_calc( 4 ) ;
}

/* a combo taken (never true: the attacker's routine_2 is tested for 7 and 5 at once) */
void combo_nando( PLAYER_WORK *w )
{
	PLAYER_WORK *vs = w->vs_player ;

	if( nando_check_ck( w ) == 0 && w->dm_dm_cnt >= 2 && vs->routine_0 == 1 && vs->routine_1 == 0
	 && vs->routine_2 == 7 && vs->routine_2 == 5 ) nando_calc( 2 ) ;
}

/* an attack (never true: nando_check_ck holds for the computer's side) */
void touroku_nando( PLAYER_WORK *w )
{
	if( nando_check_ck( w ) == 0 && w->pl_enemy_flag ) nando_calc( 1 ) ;
}

/*==============================================================*/
/*	The computer's first script, by the time and its vitality	*/
/*==============================================================*/
static void em_level_set( void )
{
	em_level_sub( &player_work[0] ) ;
	em_level_sub( &player_work[1] ) ;
}

static void em_level_sub( PLAYER_WORK *w )
{
	Uint8 t ;
	Uint8 v ;

	if( Sys->game_status == PLAY_DEMO ){
		w->em_level = 3 ;
	} else {
		t = 0 ;
		if( Sys->round_timer0 < 80 ){
			t = 1 ;
			if( Sys->round_timer0 < 60 ){
				t = 2 ;
				if( Sys->round_timer0 < 40 ) t = 3 ;
			}
		}
		v = 0 ;
		if( w->damage_new < 11200 ){
			v = 1 ;
			if( w->damage_new < 7200 ){
				v = 2 ;
				if( w->damage_new < 3200 ) v = 3 ;
			}
		}
		if( t <= v ) w->em_level = v ;
		else w->em_level = t ;
	}
}

/*==============================================================*/
/*	A round's start: where the computer's scripts start, by		*/
/*	chance														*/
/*==============================================================*/
void oni_tbl_set( void )
{
	PICK_TBL oni_tbl_work ;
	Sint8 *ptr ;
	Sint8 n ;
	Sint8 i ;
	Sint8 j ;
	Sint8 k ;

	if( Sys->country_flag || Sys->game_status == PLAY_DEMO ){
		oni_country() ;
		goto end ;
	}
	n = Sys->stage ;
	if( n >= 5 ) n = 5 ;
	n *= 2 ;
	ptr = &pick_tbl[Sys->nando1][Sys->round & 3][n] ;
	i = 0 ;
	while( i < 32 ){
		oni_tbl_work.no[i] = 64 ;
		i ++ ;
	}
	j = 0 ;
	k = *ptr ++ ;
	if( k ){
		for( k -- ; k >= 0 ; k --, j ++ ) oni_tbl_work.no[j] = 0 ;
	}
	if( k = *ptr ){
		for( k -- ; k >= 0 ; k -- ) oni_tbl_work.no[j] = 32 ;
	}
	if( player_work[0].pl_enemy_flag ) player_work[0].em_pick_top = oni_tbl_work.no[Rnd() & 31] ;
	else player_work[1].em_pick_top = oni_tbl_work.no[Rnd() & 31] ;
end :
	;
}

static void oni_country( void )
{
	if( player_work[0].pl_enemy_flag ) player_work[0].em_pick_top = 64 ;
	else player_work[1].em_pick_top = 64 ;
}

void cpu_level_none( void )
{
}
