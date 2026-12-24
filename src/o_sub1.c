/* Small routines for the works and the system: the random numbers, the sides' switches and their
   checks, whether a work is on the screen, the direction between two places and a move along one,
   the LZ unpacker and the board's settings copied into Sys; on the Dreamcast also the replays, the
   network game's colours and data, and the downloaded patches. */
#include "work.h"
#include "o_sub1.h"
#include "scr.h"
#include "key.h"
#ifndef TARGET_DC
#include "naomi.h"
#endif

#ifdef TARGET_DC
extern void *memcpy( void *s1, const void *s2, unsigned long n ) ;
extern void *memset( void *s, int c, unsigned long n ) ;
extern char *strcpy( char *s1, const char *s2 ) ;
extern char *strncpy( char *s1, const char *s2, unsigned long n ) ;
extern Sint8 USER_PL_ID ;	/* in a network game, the side that is this console's */
extern int sprintf( char *s, const char *format, ... ) ;
extern int rtc_date_get( SYS_RTC_DATE *date ) ;
extern int serial_get( char *buf ) ;
extern void TrainingControll( void ) ;

extern char net_my_id[8] ;	/* this side's player */
extern char net_my_handle[18] ;
extern Uint8 USER_RANK ;	/* and rank */
extern char net_riv_id[8] ;	/* the other side's player */
extern char net_riv_handle[18] ;
extern Uint16 net_riv_rank ;	/* and rank */
extern SW_WORK net_game_sw2[2] ;	/* each side's keys in a network game */
extern int player_face_type_check( int side, int groove ) ;	/* 1 for the S, N and K grooves, and for a side's edited one like them */
extern void AdjustScreen( void ) ;
extern Uint16 *net_word_send_p ;	/* the words to send with the keys */
extern Uint16 *net_word_recv_p ;	/* where the words received go */
extern Uint8 net_word_left ;	/* the bytes left to send */

static void sw_data_conv_sub( int id ) ;
void Replay_record_main( void ) ;
void Replay_play_main( void ) ;
static void Replay_common_init( void ) ;
static void Replay_record_sub( int i, int net ) ;
void Replay_record_pause( void ) ;
static void Replay_play_sub( int side ) ;
void net_patch_init( void ) ;
void net_rule_set( void *data ) ;
#endif
static int demo_cut_sub( Uint16 sw ) ;

static Uint8 Krnd1 ;
static Uint8 Krnd0 ;
#ifdef TARGET_US
static Uint32 unk_us_work[7] ;	/* on the US disc, never used */
#endif
#ifdef TARGET_DC
static Uint16 rec_frame[2] ;	/* each side's frames with its keys as they are */
static Uint16 play_now[2] ;	/* each side's keys played back */
static Uint32 rec_cnt[2] ;	/* each side's words of keys recorded */
static Uint32 play_cnt[2] ;	/* and played back */
static struct {
	Uint16	now;	/* 000: the keys played back */
	Uint16	old;	/* 002: and the frame before */
	Uint16	on;	/* 004: newly pressed */
	Uint16	unk_06;
	Uint16	off;	/* 008: newly released */
	Uint16	unk_0a;
} play_key[2] ;
static Uint8 rec_skip ;	/* the first frame not recorded */
static char rec_serial[64] ;	/* the console's serial number, as serial_get writes it */
static Uint16 key_bit[2][8] ;	/* each side's pad buttons, by their places */

static char *chr_name_tbl[PL_MAX] = {	/* each character's name in three letters */
	"RYU", "KEN", "CHU", "GUI", "ZAN", "DHA", "HON", "BLA", "BAL", "SAG", "VEG", "SAK", "CAM", "GOU", "MOR", "RY2",
	"KYO", "IOR", "TER", "RYO", "MAI", "KIM", "GEE", "YAM", "RAI", "RUG", "VIC", "BEN", "YUR", "KIN", "NAK", "IO2",
	"BIS", "DAN", "JOE", "EAG", "MAK", "KSK", "ATH", "CHA", "TOD", "ROK", "HIB", "HAO", "YUN", "SGK", "GOD", "ROL"
} ;

static Uint16 key_bit_tbl[8] = {	/* the pad's button in each place */
	KEY_LP, KEY_MP, KEY_HP, KEY_LK, KEY_MK, KEY_HK, 0, 0
} ;
static Uint16 key_conf_tbl[13] = {	/* the keys each choice of the key config gives */
	KEY_LP, KEY_MP, KEY_HP, KEY_LK, KEY_MK, KEY_HK, KEY_PUNCH, KEY_KICK,
	KEY_LP | KEY_LK, KEY_MP | KEY_MK, KEY_HP | KEY_HK, KEY_START | KEY_LK, 0
} ;
static char rank_tbl[] = "RQPONMLKJIHGFEDCBASs" ;	/* a network player's rank as a letter */
#endif


/****************************************************************/
/*			Start the random numbers							*/
/****************************************************************/
void RndInit( void )
{
	Krnd1 = 1 ;
	Krnd0 = 0xc3 ;
}

/****************************************************************/
/*			The next random number, 0 to 255					*/
/****************************************************************/
Uint32 Rnd( void )
{
	Uint16 tmp ;
	int n ;

	tmp = ( Krnd1 << 8 ) + Krnd0 ;
	n = tmp * 3 / 256 ;
	Krnd0 += n ;
	Krnd1 = n ;
	return Krnd0 ;
}

/****************************************************************/
/*			Each fighter given its side's switches, and a copy	*/
/*			of them for the frame								*/
/****************************************************************/
void sw_set( void )
{
	player_work[0].sys_sw_buff = &Psw[0] ;
	player_work[1].sys_sw_buff = &Psw[1] ;
#ifdef TARGET_DC
	sw_data_conv_sub( 0 ) ;
	sw_data_conv_sub( 1 ) ;
#else
	Csw[0] = Psw[0] ;
	Csw[1] = Psw[1] ;
#endif
	player_work[0].sw_buff = &Csw[0] ;
	player_work[1].sw_buff = &Csw[1] ;
#ifdef TARGET_DC
	if( Sys->cs_mode_flag == HOME_TRAINING ) TrainingControll() ;
	else if( Sys->replay_status == REPLAY_REC ) Replay_record_main() ;
	else if( Sys->replay_status == REPLAY_PLAY && !( ReplayWork.info.battle_type & 0x10 ) ) Replay_play_main() ;
#endif
}

#ifdef TARGET_DC
/*==============================================================*/
/*			The side's pad turned into the game's keys by its	*/
/*			key config, with the newly pressed and released		*/
/*==============================================================*/
static void sw_data_conv_sub( int id )
{
	SW_WORK *sw ;
	Uint16 *ptr ;
	Uint16 wk, cid ;
	int ctr ;

	for( ctr = 0 ; ctr < 8 ; ctr ++ ) key_bit[id][ctr] = Psw[id].new & key_bit_tbl[ctr] ;
	wk = 0 ;
	ptr = CS_Option_Work.key_conf[id].key ;
	for( ctr = 0 ; ctr < 8 ; ctr ++ ){
		if( key_bit[id][ctr] ){
			cid = ptr[ctr] ;
			wk |= key_conf_tbl[cid] ;
		}
	}
	sw = &Csw[id] ;
	sw->old = sw->new ;
	sw->new = wk | ( Psw[id].new & ( KEY_START | KEY_LEVER ) ) ;
	sw->on = sw->new & ~sw->old ;
	sw->off = ~sw->new & sw->old ;
}
#endif

/****************************************************************/
/*			Start pressed on a side that plays					*/
/****************************************************************/
int Start_demo_cut( void )
{
	return demo_cut_sub( KEY_START ) ;
}

/****************************************************************/
/*			Start or a button pressed on a side that plays		*/
/****************************************************************/
int Game_demo_cut( void )
{
	return demo_cut_sub( KEY_START | KEY_BUTTON ) ;
}

/****************************************************************/
/*			The same before the sides play: on the sides that	*/
/*			entered the game									*/
/****************************************************************/
int Clear_demo_cut( void )
{
	int flag = 0 ;

	if( Sys->entry_flag ) return Game_demo_cut() ;
	else {
		if( Sys->player_flag & 1 ) if( player_work[0].sys_sw_buff->on & ( KEY_START | KEY_BUTTON ) ) flag = 1 ;
		if( Sys->player_flag & 2 ) if( player_work[1].sys_sw_buff->on & ( KEY_START | KEY_BUTTON ) ) flag = 1 ;
	}
	return flag ;
}

/*==============================================================*/
/*			One of the switches sw pressed on a side that plays	*/
/*==============================================================*/
static int demo_cut_sub( Uint16 sw )
{
	int ret = 0 ;

	if( Sys->entry_flag & 1 ) if( player_work[0].sw_buff->on & sw ) ret = 1 ;
	if( Sys->entry_flag & 2 ) if( player_work[1].sw_buff->on & sw ) ret = 1 ;
	return ret ;
}

#ifdef CVS2_REV2
/****************************************************************/
/*			Start or a button pressed on a side that may pause	*/
/****************************************************************/
int Replay_demo_cut( void )
{
	int ret = 0 ;

	if( Sys->cs_player_flag & 1 ) if( player_work[0].sw_buff->on & ( KEY_START | KEY_BUTTON ) ) ret = 1 ;
	if( Sys->cs_player_flag & 2 ) if( player_work[1].sw_buff->on & ( KEY_START | KEY_BUTTON ) ) ret = 1 ;
	return ret ;
}

#endif
/****************************************************************/
/*			Do nothing											*/
/****************************************************************/
void pl_screen_ck( PLAYER_WORK *w )
{
}

/****************************************************************/
/*			Whether the work is on the screen: 1 it is, 0 it	*/
/*			is not												*/
/****************************************************************/
int screen_in_ck( PLAYER_WORK *w )
{
	int x, y ;

	x = scroll_work.center_x.w.h ;
	if( x + scroll_work.limit_l > w->xyz.x.w.h + w->range_l ) return 0 ;
	if( x + scroll_work.limit_r < w->xyz.x.w.h - w->range_r ) return 0 ;
	y = scroll_work.center_y.w.h ;
	if( y + scroll_work.limit_u + 224 < w->xyz.y.w.h + w->range_u ) return 0 ;
	if( y + scroll_work.limit_d > w->xyz.y.w.h - w->range_d ) return 0 ;
	return 1 ;
}

/****************************************************************/
/*			Whether the work is on the screen across			*/
/****************************************************************/
int screen_lr_ck( PLAYER_WORK *w )
{
	int x ;

	x = scroll_work.center_x.w.h ;
	if( x + scroll_work.limit_l > w->xyz.x.w.h + w->range_l ) return 0 ;
	if( x + scroll_work.limit_r < w->xyz.x.w.h - w->range_r ) return 0 ;
	return 1 ;
}

/****************************************************************/
/*			Whether the work is on the screen up and down		*/
/****************************************************************/
int scr_in_y_ck( PLAYER_WORK *w )
{
	int y ;

	y = scroll_work.center_y.w.h ;
	if( y + scroll_work.limit_u + 224 < w->xyz.y.w.h + w->range_u ) return 0 ;
	if( y + scroll_work.limit_d > w->xyz.y.w.h - w->range_d ) return 0 ;
	return 1 ;
}

/****************************************************************/
/*			The direction from one place to another, 0 to 255	*/
/****************************************************************/
int caldir_xyz( XYZ *from, XYZ *to )
{
	Float a ;
	int dir ;

	a = ANG_DEG( nlArcTan2( to->y.w.h - from->y.w.h, to->x.w.h - from->x.w.h ) ) ;
	if( a < 0.0f ) a += 360.0f ;
	dir = 64 - ( int )( a * 256.0f / 360.0f ) ;
	return dir ;
}

/****************************************************************/
/*			Move the work spd along its direction				*/
/****************************************************************/
void dir_move( PLAYER_WORK *w, Sint16 spd )
{
	Float s ;
	Sint16 rad ;
	Float f ;

	s = spd * 256.0f ;
	rad = ( ( 40 - w->dir ) & 31 ) << 11 ;
	f = s * nlCos( DEG_ANG( ANG_DEG( rad ) ) ) * 1000.0f / 100000.0f * 416.0f ;
	w->xyz.x.l += ( int )f ;
	f = s * nlSin( DEG_ANG( ANG_DEG( rad ) ) ) * 1000.0f / 125000.0f * 512.0f ;
	w->xyz.y.l += ( int )f ;
}

/****************************************************************/
/*			Unpack src's words into dst							*/
/****************************************************************/
void lz_unpack16( Sint16 *src, Uint16 *dst )
{
	Uint16 *p ;
	int flag ;
	int bit = 0 ;
	Uint32 w, n ;

	for( ;; ){
		if( !bit ){
			flag = *src ++ ;
			bit = 0x8000 ;
		}
		if( flag & bit ){
			w = *src ++ & 0xffff ;
			if( w >> 11 ){
				n = w >> 11 ;
				w = w & 0x7ff ;
			} else n = *src ++ & 0xffff ;
			if( !w ){
				if( !n ) return ;
				do {
					*dst ++ = 0 ;
				} while( --n ) ;
			} else {
				p = dst - w ;
				do {
					*dst ++ = *p ++ ;
				} while( --n ) ;
			}
		} else {
			*dst ++ = *src ++ ;
		}
		bit >>= 1 ;
	}
}

#ifdef TARGET_DC
/****************************************************************/
/*			The replay's end: the keys recorded full, or played	*/
/*			back to their end									*/
/****************************************************************/
int Replay_status( void )
{
	if( Sys->replay_status == REPLAY_REC ){
		if( rec_cnt[0] >= 0xd58 || rec_cnt[1] >= 0xd58 ) return -1 ;
	}
	else if( Sys->replay_status == REPLAY_PLAY ){
		if( play_cnt[0] > ReplayWork.key_max_idx[0] || play_cnt[1] > ReplayWork.key_max_idx[1] ) return -1 ;
	}
	return 0 ;
}

/****************************************************************/
/*			No replay											*/
/****************************************************************/
void Replay_stop( void )
{
	Sys->replay_status = 0 ;
}

/*==============================================================*/
/*			Both sides' keys taken as changed					*/
/*==============================================================*/
static void Replay_common_init( void )
{
	Csw[0].new = 0 ;
	Csw[1].new = 0 ;
}

/****************************************************************/
/*			The replay's file begun: the match's settings, the	*/
/*			teams and their text, and the recording started		*/
/****************************************************************/
void Replay_record( void )
{
	EDIT_GROOVE *g0, *g1 ;
	int side, i ;
	int top ;	/* where this side's names start in the text */

	rtc_date_get( ( SYS_RTC_DATE * )&ReplayWork ) ;
	rec_cnt[0] = 0 ;
	rec_cnt[1] = 0 ;
	rec_frame[0] = 0 ;
	rec_frame[1] = 0 ;
	ReplayWork.info.battle_type = Sys->battle_type ;
	ReplayWork.entry_flag = 0 ;
	if( Sys->cs_mode_flag == HOME_NETWORK ) ReplayWork.entry_flag = Sys->entry_flag ;
	else {
		if( !CS_Option_Work.vs_1p ) ReplayWork.entry_flag |= 1 ;
		if( !CS_Option_Work.vs_2p ) ReplayWork.entry_flag |= 2 ;
	}
	ReplayWork.krnd = Krnd0 << 8 | Krnd1 ;
	ReplayWork.nando = Sys->nando1 ;
	ReplayWork.handicap[0] = Sys->handicap[0] ;
	ReplayWork.handicap[1] = Sys->handicap[1] ;
	if( ReplayWork.entry_flag != 3 ){
		ReplayWork.info.battle_type |= 0x20 ;
		ReplayWork.rounds = CS_Option_Work.round_2p + 1 ;
	}
	else if( Sys->cs_mode_flag == HOME_NETWORK ){
		ReplayWork.info.battle_type |= 0x10 ;
		ReplayWork.rounds = Sys->round_mode ;
	}
	else ReplayWork.rounds = CS_Option_Work.round_2p + 1 ;
	ReplayWork.stage_type = stage_type ;
	ReplayWork.key_max_idx[0] = 0 ;
	ReplayWork.key_max_idx[1] = 0 ;
	for( side = 0 ; side < 2 ; side ++ ){
		for( i = 0 ; i < 3 ; i ++ ){
			ReplayWork.info.pl_type[side][i] = player_work[side].team_pl_type[i] ;
			ReplayWork.pl_col[side][i] = player_work[side].team_color[i] ;
			ReplayWork.ratio[side][i] = player_work[side].team_ratio[i] ;
			ReplayWork.pl_seq[side][i] = player_work[side].team_order[i] ;
			if( Sys->cs_mode_flag == HOME_NETWORK ){
				memcpy( &ReplayWork.pal[( side * 3 + i ) * 32], member_col[side * 3 + i], 32 ) ;
				if( side == USER_PL_ID ) memcpy( ReplayWork.edit_name[side * 3 + i], PlayerName[player_work[side].team_pl_type[i]], 8 ) ;
				else memcpy( ReplayWork.edit_name[side * 3 + i], CS_net_vsconf->name[player_work[side].team_pl_type[i]], 8 ) ;
			}
			else {
				memcpy( &ReplayWork.pal[( side * 3 + i ) * 32], EditColor[player_work[side].team_pl_type[i]], 32 ) ;
				memcpy( ReplayWork.edit_name[side * 3 + i], PlayerName[player_work[side].team_pl_type[i]], 8 ) ;
			}
		}
		ReplayWork.info.pl_num[side] = player_work[side].team_cnt ;
		ReplayWork.pl_mode[side] = player_work[side].groove ;
	}
	ReplayWork.info.groove = ReplayWork.pl_mode[0] > 5 ? 6 : ReplayWork.pl_mode[0] ;
	ReplayWork.info.groove |= ReplayWork.pl_mode[1] > 5 ? 0x60 : ReplayWork.pl_mode[1] << 4 ;
	ReplayWork.damage_level = Sys->damage_level ;
	ReplayWork.turbo_mode = Sys->turbo_mode ;
	ReplayWork.timer_level = Sys->timer_type ;
	ReplayWork.train_mode[0] = Sys->life_type[1] << 4 | Sys->life_type[0] ;
	ReplayWork.train_mode[1] = Sys->guard_type[1] << 4 | Sys->guard_type[0] ;
	ReplayWork.train_mode[2] = Sys->super_type[1] << 4 | Sys->super_type[0] ;
	ReplayWork.train_mode[3] = Sys->guard_gauge_mode[1] << 4 | Sys->guard_gauge_mode[0] ;
	if( Sys->pit_off_flag ) ReplayWork.stage_type |= 0x80 ;
	memcpy( ReplayWork.patch_buff, patch_data, sizeof( ReplayWork.patch_buff ) ) ;
	if( Sys->cs_mode_flag == HOME_NETWORK && USER_PL_ID ){
		g0 = &CS_net_vsconf->edit_groove[0] ;
		if( player_work[0].groove == 7 ) g0 = &CS_net_vsconf->edit_groove[1] ;
	}
	else {
		g0 = &CS_Groove_Work[0] ;
		if( player_work[0].groove == 7 ) g0 = &CS_Groove_Work[1] ;
	}
	if( Sys->cs_mode_flag == HOME_NETWORK && USER_PL_ID != 1 ){
		g1 = &CS_net_vsconf->edit_groove[0] ;
		if( player_work[1].groove == 7 ) g1 = &CS_net_vsconf->edit_groove[1] ;
	}
	else {
		g1 = &CS_Groove_Work[0] ;
		if( player_work[1].groove == 7 ) g1 = &CS_Groove_Work[1] ;
	}
	ReplayWork.gauge = g1->gauge << 4 | g0->gauge ;
	ReplayWork.blocking = g1->block << 4 | g0->block ;
	ReplayWork.chain_combo = g1->chain << 4 | g0->chain ;
	ReplayWork.just_diffence = g1->just << 4 | g0->just ;
	ReplayWork.air_chain_combo = g1->air_chain << 4 | g0->air_chain ;
	ReplayWork.sp_combo_cancel = g1->sp_cancel << 4 | g0->sp_cancel ;
	ReplayWork.cancel_nml_moves = g1->nm_cancel << 4 | g0->nm_cancel ;
	ReplayWork.dash = g1->step << 4 | g0->step ;
	ReplayWork.run = g1->run << 4 | g0->run ;
	ReplayWork.rolling = g1->roll << 4 | g0->roll ;
	ReplayWork.dodge = g1->dodge << 4 | g0->dodge ;
	ReplayWork.counter_attack = g1->gc_attack << 4 | g0->gc_attack ;
	ReplayWork.counter_movement = g1->gc_move << 4 | g0->gc_move ;
	ReplayWork.air_guard = g1->air_guard << 4 | g0->air_guard ;
	ReplayWork.small_jump = g1->small_jump << 4 | g0->small_jump ;
	ReplayWork.tactical_recovery = g1->late_up << 4 | g0->late_up ;
	ReplayWork.safe_fall = g1->down_recover << 4 | g0->down_recover ;
	memset( ReplayWork.key, 0, sizeof( ReplayWork.key ) ) ;
	ReplayWork.info.be_flag = 1 ;
	ReplayWork.crc_align = 0 ;
	Replay_common_init() ;
	rec_skip = 1 ;

	/* the text: its kind and date */
	strcpy( &ReplayWork.up_data[0], "ULD=" ) ;
	sprintf( &ReplayWork.up_data[4], "%1c%1c%1c%1c", '0' + ( ReplayWork.info.battle_type & 15 ), '0' + ( ReplayWork.info.battle_type >> 4 ), '0',
			'0' + ( ( ReplayWork.info.battle_type >> 4 ) & 1 ? USER_PL_ID : 0 ) ) ;
	sprintf( &ReplayWork.up_data[8], "%04d%02d%02d%02d%02d", ReplayWork.info.year, ReplayWork.info.month, ReplayWork.info.day,
			ReplayWork.info.hour, ReplayWork.info.minute, ReplayWork.info.second ) ;

	/* side 1: its team, its members' names, its player and rank */
	sprintf( &ReplayWork.up_data[22], "%3s%3s%3s%1c%1c%1c%1c",
			chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[0][0]],
			ReplayWork.info.pl_type[0][1] != -1 ? chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[0][1]] : "XXX",
			ReplayWork.info.pl_type[0][2] != -1 ? chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[0][2]] : "XXX",
			'0' + ReplayWork.pl_mode[0],
			ReplayWork.ratio[0][0] > 3 ? 'X' : '0' + ReplayWork.ratio[0][0],
			ReplayWork.ratio[0][1] > 3 ? 'X' : '0' + ReplayWork.ratio[0][1],
			ReplayWork.ratio[0][2] > 3 ? 'X' : '0' + ReplayWork.ratio[0][2] ) ;
	top = 35 ;
	memset( &ReplayWork.up_data[top], 0, 24 ) ;
	if( Sys->cs_mode_flag == HOME_NETWORK ){
		for( i = 0 ; i < 3 ; i ++ ){
			if( player_work[0].team_pl_type[i] >= 0 ){
				if( !USER_PL_ID ) memcpy( &ReplayWork.up_data[top + i * 8], PlayerName[player_work[0].team_pl_type[i]], 8 ) ;
				else memcpy( &ReplayWork.up_data[top + i * 8], CS_net_vsconf->name[player_work[0].team_pl_type[i]], 8 ) ;
			}
		}
	}
	else {
		for( i = 0 ; i < 3 ; i ++ ){
			if( player_work[0].team_pl_type[i] >= 0 ) memcpy( &ReplayWork.up_data[top + i * 8], PlayerName[player_work[0].team_pl_type[i]], 8 ) ;
		}
	}
	for( i = 0 ; i < 24 ; i ++ ) ReplayWork.up_data[top + i] += 32 ;
	strncpy( &ReplayWork.up_data[59], USER_PL_ID ? net_riv_handle : net_my_handle, 18 ) ;
	strncpy( &ReplayWork.up_data[77], USER_PL_ID ? net_riv_id : net_my_id, 8 ) ;
	ReplayWork.up_data[85] = USER_PL_ID ? rank_tbl[net_riv_rank] : rank_tbl[USER_RANK] ;

	/* and side 2 */
	sprintf( &ReplayWork.up_data[86], "%3s%3s%3s%1c%1c%1c%1c",
			chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[1][0]],
			ReplayWork.info.pl_type[1][1] != -1 ? chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[1][1]] : "XXX",
			ReplayWork.info.pl_type[1][2] != -1 ? chr_name_tbl[( Uint8 )ReplayWork.info.pl_type[1][2]] : "XXX",
			'0' + ReplayWork.pl_mode[1],
			ReplayWork.ratio[1][0] > 3 ? 'X' : '0' + ReplayWork.ratio[1][0],
			ReplayWork.ratio[1][1] > 3 ? 'X' : '0' + ReplayWork.ratio[1][1],
			ReplayWork.ratio[1][2] > 3 ? 'X' : '0' + ReplayWork.ratio[1][2] ) ;
	top = 99 ;
	memset( &ReplayWork.up_data[top], 0, 24 ) ;
	if( Sys->cs_mode_flag == HOME_NETWORK ){
		for( i = 0 ; i < 3 ; i ++ ){
			if( player_work[1].team_pl_type[i] >= 0 ){
				if( USER_PL_ID == 1 ) memcpy( &ReplayWork.up_data[top + i * 8], PlayerName[player_work[1].team_pl_type[i]], 8 ) ;
				else memcpy( &ReplayWork.up_data[top + i * 8], CS_net_vsconf->name[player_work[1].team_pl_type[i]], 8 ) ;
			}
		}
	}
	else {
		for( i = 0 ; i < 3 ; i ++ ){
			if( player_work[1].team_pl_type[i] >= 0 ) memcpy( &ReplayWork.up_data[top + i * 8], PlayerName[player_work[1].team_pl_type[i]], 8 ) ;
		}
	}
	for( i = 0 ; i < 24 ; i ++ ) ReplayWork.up_data[top + i] += 32 ;
	strncpy( &ReplayWork.up_data[123], USER_PL_ID ? net_my_handle : net_riv_handle, 18 ) ;
	strncpy( &ReplayWork.up_data[141], USER_PL_ID ? net_my_id : net_riv_id, 8 ) ;
	ReplayWork.up_data[149] = USER_PL_ID ? rank_tbl[USER_RANK] : rank_tbl[net_riv_rank] ;
	serial_get( rec_serial ) ;
	memcpy( ReplayWork.pIID, rec_serial, 8 ) ;
	Sys->replay_status = REPLAY_REC ;
}

/*==============================================================*/
/*			The side's keys of the frame before written, with	*/
/*			the frames they were held							*/
/*==============================================================*/
static void Replay_record_sub( int i, int net )
{
	SW_WORK *sw ;
	Uint16 key ;

	if( player_work[i].pl_enemy_flag ) return ;
	if( net ) sw = &net_game_sw2[i] ;
	else sw = &Csw[i] ;
	key = 0 ;
	if( sw->old & KEY_UP ) key |= 0x8000 ;
	if( sw->old & KEY_DOWN ) key |= 0x4000 ;
	if( sw->old & KEY_LEFT ) key |= 0x1000 ;
	if( sw->old & KEY_RIGHT ) key |= 0x2000 ;
	if( sw->old & KEY_LP ) key |= 0x800 ;
	if( sw->old & KEY_MP ) key |= 0x400 ;
	if( sw->old & KEY_HP ) key |= 0x200 ;
	if( sw->old & KEY_LK ) key |= 0x100 ;
	if( sw->old & KEY_MK ) key |= 0x80 ;
	if( sw->old & KEY_HK ) key |= 0x40 ;
	if( sw->old & KEY_START ) key |= 0x20 ;
	ReplayWork.key[i][rec_cnt[i]] = key ;
	if( rec_frame[i] ){
		if( rec_frame[i] > 15 ){
			ReplayWork.key[i][rec_cnt[i]] |= 16 ;
			ReplayWork.key[i][rec_cnt[i] + 1] = rec_frame[i] ;
			rec_cnt[i] += 2 ;
		}
		else {
			ReplayWork.key[i][rec_cnt[i]] |= rec_frame[i] & 15 ;
			rec_cnt[i] ++ ;
		}
		rec_frame[i] = 0 ;
	}
	else rec_cnt[i] ++ ;
	ReplayWork.key_max_idx[i] = rec_cnt[i] ;
}

/****************************************************************/
/*			Each side's keys recorded as they change			*/
/****************************************************************/
void Replay_record_main( void )
{
	int side ;

	if( Sys->cs_mode_flag == HOME_NETWORK ) return ;
	if( rec_skip ){
		rec_skip = 0 ;
		return ;
	}
	for( side = 0 ; side < 2 ; side ++ ){
		if( rec_cnt[side] >= 0xd58 ) continue ;
		if( Csw[side].old != Csw[side].new || rec_frame[side] >= 0xffff ) Replay_record_sub( side, 0 ) ;
		else rec_frame[side] ++ ;
	}
}

/****************************************************************/
/*			The same with the network game's keys				*/
/****************************************************************/
void Replay_record_net( void )
{
	int side ;

	if( rec_skip ){
		rec_skip = 0 ;
		return ;
	}
	for( side = 0 ; side < 2 ; side ++ ){
		if( rec_cnt[side] >= 0xd58 ) continue ;
		if( net_game_sw2[side].old != net_game_sw2[side].new || rec_frame[side] >= 0xffff ) Replay_record_sub( side, 1 ) ;
		else rec_frame[side] ++ ;
	}
}

/****************************************************************/
/*			The recording ended: each side's last keys written	*/
/****************************************************************/
void Replay_record_pause( void )
{
	int i ;

	for( i = 0 ; i < 2 ; i ++ ){
		if( rec_cnt[i] >= 0xd58 ) continue ;
		Replay_record_sub( i, Sys->cs_mode_flag == HOME_NETWORK ? 1 : 0 ) ;
	}
	Sys->replay_status = REPLAY_END ;
}

/****************************************************************/
/*			The recording started again							*/
/****************************************************************/
void Replay_record_continue( void )
{
	Sys->replay_status = REPLAY_REC ;
}

/****************************************************************/
/*			The network game's recording ended, with the		*/
/*			sides' teams shown									*/
/****************************************************************/
void replay_net_end( void )
{
	if( Sys->replay_status == 0 ) return ;
	Replay_record_pause() ;
	Sys->replay_status = 0 ;
	ReplayWork.info.winner = Sys->win_player ;
	ReplayWork.up_data[6] = Sys->win_player + '0' ;
}

/****************************************************************/
/*			The replay's playback begun							*/
/****************************************************************/
void replay_play_init( void )
{
	Sys->replay_status = REPLAY_PLAY ;
	play_cnt[0] = 0 ;
	play_cnt[1] = 0 ;
	rec_frame[0] = 0 ;
	rec_frame[1] = 0 ;
	play_now[0] = 0 ;
	play_now[1] = 0 ;
	Replay_common_init() ;
	play_key[0].now = 0 ;
	play_key[1].now = 0 ;
	Krnd0 = ReplayWork.krnd >> 8 ;
	Krnd1 = ReplayWork.krnd ;
	Sys->nando1 = ReplayWork.nando ;
	nando_init() ;
	Sys->handicap[0] = ReplayWork.handicap[0] ;
	Sys->handicap[1] = ReplayWork.handicap[1] ;
	rec_skip = 1 ;
}

/****************************************************************/
/*			The match's settings from the replay's, as its		*/
/*			playback starts										*/
/****************************************************************/
void Replay_play_set( void )
{
	PLAYER_WORK *pl ;
	int side, i ;

	play_cnt[0] = 0 ;
	play_cnt[1] = 0 ;
	rec_frame[0] = 0 ;
	rec_frame[1] = 0 ;
	play_now[0] = 0 ;
	play_now[1] = 0 ;
	Sys->battle_type = ReplayWork.info.battle_type & 15 ;
	Sys->round_mode = 0 ;
	if( Sys->battle_type == BATTLE_SINGLE ){
		Sys->round_mode = ReplayWork.rounds ;
		Sys->fix_mode = 1 ;
	}
	if( Sys->battle_type == BATTLE_3ON3 ){
		Sys->round_mode = 0 ;
		Sys->fix_mode = 3 ;
	}
	stage_type = ReplayWork.stage_type & 127 ;
	Sys->entry_flag = ReplayWork.entry_flag ;
	Sys->timer_type = ReplayWork.timer_level ;
	Sys->damage_level = ReplayWork.damage_level ;
	Sys->turbo_mode = ReplayWork.turbo_mode ;
	Sys->pit_off_flag = ReplayWork.stage_type >> 7 & 1 ;
	Sys->life_type[0] = ReplayWork.train_mode[0] & 15 ;
	Sys->life_type[1] = ReplayWork.train_mode[0] >> 4 ;
	Sys->guard_type[0] = ReplayWork.train_mode[1] & 15 ;
	Sys->guard_type[1] = ReplayWork.train_mode[1] >> 4 ;
	Sys->super_type[0] = ReplayWork.train_mode[2] & 15 ;
	Sys->super_type[1] = ReplayWork.train_mode[2] >> 4 ;
	Sys->guard_gauge_mode[0] = ReplayWork.train_mode[3] & 15 ;
	Sys->guard_gauge_mode[1] = ReplayWork.train_mode[3] >> 4 ;
	Sys->ed_ability[0][0] = ( ReplayWork.blocking & 15 ) | ( ReplayWork.just_diffence & 15 ) << 1
	  | ( ReplayWork.chain_combo & 15 ) << 2 | ( ReplayWork.air_chain_combo & 15 ) << 3
	  | ( ReplayWork.sp_combo_cancel & 15 ) << 4 | ( ReplayWork.cancel_nml_moves & 15 ) << 5
	  | ( ReplayWork.dash & 15 ) << 6 | ( ReplayWork.run & 15 ) << 7
	  | ( ReplayWork.rolling & 15 ) << 8 | ( ReplayWork.dodge & 15 ) << 9
	  | ( ReplayWork.counter_attack & 15 ) << 10 | ( ReplayWork.counter_movement & 15 ) << 11
	  | ( ReplayWork.air_guard & 15 ) << 12 | ( ReplayWork.small_jump & 15 ) << 13
	  | ( ReplayWork.tactical_recovery & 15 ) << 14 | ( ReplayWork.safe_fall & 15 ) << 15 ;
	Sys->ed_gauge[0][0] = ReplayWork.gauge & 15 ;
	Sys->ed_ability[1][0] = ( ReplayWork.blocking >> 4 ) | ( ReplayWork.just_diffence >> 4 ) << 1
	  | ( ReplayWork.chain_combo >> 4 ) << 2 | ( ReplayWork.air_chain_combo >> 4 ) << 3
	  | ( ReplayWork.sp_combo_cancel >> 4 ) << 4 | ( ReplayWork.cancel_nml_moves >> 4 ) << 5
	  | ( ReplayWork.dash >> 4 ) << 6 | ( ReplayWork.run >> 4 ) << 7
	  | ( ReplayWork.rolling >> 4 ) << 8 | ( ReplayWork.dodge >> 4 ) << 9
	  | ( ReplayWork.counter_attack >> 4 ) << 10 | ( ReplayWork.counter_movement >> 4 ) << 11
	  | ( ReplayWork.air_guard >> 4 ) << 12 | ( ReplayWork.small_jump >> 4 ) << 13
	  | ( ReplayWork.tactical_recovery >> 4 ) << 14 | ( ReplayWork.safe_fall >> 4 ) << 15 ;
	Sys->ed_gauge[1][0] = ReplayWork.gauge >> 4 ;
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->ed_ability[i][1] = Sys->ed_ability[i][0] ;
		Sys->ed_gauge[i][1] = Sys->ed_gauge[i][0] ;
	}
	for( side = 0 ; side < 2 ; side ++ ){
		memset( &player_work[side], 0, sizeof( PLAYER_WORK ) ) ;
		player_work[side].team_cnt = ReplayWork.info.pl_num[side] ;
		player_work[side].groove = ReplayWork.pl_mode[side] ;
		player_work[side].snk_groove = player_face_type_check( player_work[side].pl_id, player_work[side].groove ) ;
		player_work[side].my_stage_num = stage_type ;
		for( i = 0 ; i < 3 ; i ++ ){
			player_work[side].team_pl_type[i] = ReplayWork.info.pl_type[side][i] ;
			player_work[side].team_color[i] = ReplayWork.pl_col[side][i] ;
			player_work[side].team_ratio[i] = ReplayWork.ratio[side][i] ;
			player_work[side].team_order[i] = ReplayWork.pl_seq[side][i] ;
		}
	}
	Sys->replay_status = REPLAY_END ;
}

/*==============================================================*/
/*			The side's next keys played back, as the game's		*/
/*			keys, with the newly pressed and released			*/
/*==============================================================*/
static void Replay_play_sub( int side )
{
	int key ;

	if( player_work[side].pl_enemy_flag ) return ;
	play_key[side].old = play_key[side].now ;
	if( play_cnt[side] > ReplayWork.key_max_idx[side] ) play_key[side].now = 0 ;
	else if( rec_frame[side] == 0 ){
		key = 0 ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x8000 ) key |= KEY_UP ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x4000 ) key |= KEY_DOWN ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x1000 ) key |= KEY_LEFT ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x2000 ) key |= KEY_RIGHT ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x800 ) key |= KEY_LP ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x400 ) key |= KEY_MP ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x200 ) key |= KEY_HP ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x100 ) key |= KEY_LK ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x80 ) key |= KEY_MK ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x40 ) key |= KEY_HK ;
		if( ReplayWork.key[side][play_cnt[side]] & 0x20 ) key |= KEY_START ;
		play_key[side].now = play_now[side] = key ;
		if( ReplayWork.key[side][play_cnt[side]] & 16 ){
			rec_frame[side] = ReplayWork.key[side][play_cnt[side] + 1] ;
			play_cnt[side] += 2 ;
		}
		else {
			rec_frame[side] = ReplayWork.key[side][play_cnt[side]] & 15 ;
			play_cnt[side] ++ ;
		}
	}
	else {
		rec_frame[side] -- ;
		play_key[side].now = play_now[side] ;
	}
	play_key[side].on = play_key[side].now & ~play_key[side].old ;
	play_key[side].off = ~play_key[side].now & play_key[side].old ;
	Csw[side].new = play_key[side].now ;
	Csw[side].old = play_key[side].old ;
	Csw[side].on = play_key[side].on ;
	Csw[side].off = play_key[side].off ;
}

/****************************************************************/
/*			Each side's keys played back						*/
/****************************************************************/
void Replay_play_main( void )
{
	int side ;

	for( side = 0 ; side < 2 ; side ++ ) Replay_play_sub( side ) ;
}

/****************************************************************/
/*			The playback ended, with each side's last keys		*/
/****************************************************************/
void Replay_play_pause( void )
{
	int i ;

	for( i = 0 ; i < 2 ; i ++ ) Replay_play_sub( i ) ;
	Sys->replay_status = REPLAY_END ;
}

/****************************************************************/
/*			The playback started again							*/
/****************************************************************/
void Replay_play_continue( void )
{
	Sys->replay_status = REPLAY_PLAY ;
}

/****************************************************************/
/*			Do nothing											*/
/****************************************************************/
void replay_dummy( void )
{
}

/****************************************************************/
/*			The options copied into Sys, and the screen's		*/
/*			position set										*/
/****************************************************************/
void CS_ConfigSet( void )
{
	Sys->sound_type = CS_Option_Work.sound_type ;
	Sys->demo_sound = 1 ;
	Sys->continue_on = 1 ;
	Sys->nando0 = CS_Option_Work.nando ;
	Sys->timer_level = 1 ;
	Sys->timer_type = CS_Option_Work.timer_level ;
	Sys->damage_level = CS_Option_Work.damage_level ;
	Sys->vms_mode = 0 ;
	Sys->unk_41 = 1 ;
	Sys->turbo_mode = CS_Option_Work.turbo_mode ;
	Sys->event_flag = 0 ;
	Sys->here_disable = 0 ;
	Sys->battle_type = BATTLE_RATIO ;
	Sys->pass_lv = 0 ;
	Sys->pass_open = 0 ;
	Sys->adjust_flag = CS_Option_Work.adjust_flag1 ;
	AdjustScreen() ;
}

/****************************************************************/
/*			The match's settings as a game starts: the teams'	*/
/*			sizes by its kind, the options, the characters that	*/
/*			may be chosen and the edited grooves				*/
/****************************************************************/
void CS_GameConfigSet( void )
{
	int i ;

	Sys->round_mode = 0 ;
	if( Sys->battle_type == BATTLE_SINGLE ){
		Sys->round_mode = 2 ;
		Sys->fix_mode = 1 ;
		Sys->member_ratio = 2 ;
	}
	if( Sys->battle_type == BATTLE_3ON3 ){
		Sys->round_mode = 0 ;
		Sys->fix_mode = 3 ;
		Sys->member_ratio = 2 ;
	}
	Sys->easy_sel_flag = CS_Option_Work.quick_select ;
	Sys->easy_continue = CS_Option_Work.quick_continue ;
	Sys->unk_134 = 0 ;
	Sys->pit_off_flag = CS_Option_Work.exop_pit_on ;
	Sys->same_char = CS_Option_Work.same_char ;
	Sys->edit_groove_flag = CS_Option_Work.edit_groove_flag ;
	Sys->ex_col_flag = 1 ;
	Sys->quick_msg_flag = 0 ;
	Sys->rebattle_flag = 0 ;
	Sys->secret_stage = CS_Option_Work.secret_stage ;
	Sys->battle_cnt = 0 ;
	Sys->net_single = 0 ;
	Sys->net_no_record = 0 ;
	Sys->nando1 = Sys->nando0 ;
	Sys->turbo_speed = 0 ;
	if( Sys->turbo_mode == 1 ) Sys->turbo_speed = 3 ;
	if( Sys->turbo_mode == 2 ) Sys->turbo_speed = 5 ;
	if( Sys->turbo_mode == 3 ) Sys->turbo_speed = 6 ;
	if( Sys->turbo_mode == 4 ) Sys->turbo_speed = 7 ;
	Sys->training = 0 ;
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->act_type[i] = 0 ;
		Sys->guard_type[i] = 0 ;
		Sys->super_type[i] = 0 ;
		Sys->life_type[i] = 0 ;
		Sys->sit_up_type[i] = 0 ;
		Sys->guard_gauge_mode[i] = 0 ;
	}
	if( Sys->cs_mode_flag != HOME_NETWORK ){
		Sys->life_type[0] = CS_Option_Work.vital_mode_1p ;
		Sys->life_type[1] = CS_Option_Work.vital_mode_2p ;
		Sys->guard_type[0] = CS_Option_Work.dummy_guard_1p ;
		Sys->guard_type[1] = CS_Option_Work.dummy_guard_2p ;
		Sys->super_type[0] = CS_Option_Work.gauge_mode_1p ;
		Sys->super_type[1] = CS_Option_Work.gauge_mode_2p ;
		Sys->guard_gauge_mode[0] = CS_Option_Work.guard_gauge_mode_1p ;
		Sys->guard_gauge_mode[1] = CS_Option_Work.guard_gauge_mode_2p ;
	}
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->use_player[i] = chr_open_bit[i] ;
		Sys->col_player[i] = col_open_bit[i] ;
	}
#ifdef HOST_PORT
	if( host_unlock ){	/* both bosses and the hidden stages, for this game only: nothing is saved */
		Sys->use_player[0] = 0xffffffff ;
		Sys->use_player[1] = 0xffff ;
		Sys->secret_stage = 3 ;
	}
#endif
	if( Sys->edit_groove_flag ){
		for( i = 0 ; i < 2 ; i ++ ){
			Sys->ed_ability[0][i] = CS_Groove_Work[i].block | CS_Groove_Work[i].just << 1 | CS_Groove_Work[i].chain << 2 | CS_Groove_Work[i].air_chain << 3
			  | CS_Groove_Work[i].sp_cancel << 4 | CS_Groove_Work[i].nm_cancel << 5 | CS_Groove_Work[i].step << 6 | CS_Groove_Work[i].run << 7 | CS_Groove_Work[i].roll << 8
			  | CS_Groove_Work[i].dodge << 9 | CS_Groove_Work[i].gc_attack << 10 | CS_Groove_Work[i].gc_move << 11 | CS_Groove_Work[i].air_guard << 12 | CS_Groove_Work[i].small_jump << 13
			  | CS_Groove_Work[i].late_up << 14 | CS_Groove_Work[i].down_recover << 15 ;
			Sys->ed_gauge[0][i] = CS_Groove_Work[i].gauge ;
		}
	}
	else {
		for( i = 0 ; i < 2 ; i ++ ){
			Sys->ed_ability[0][i] = 0 ;
			Sys->ed_gauge[0][i] = 0 ;
		}
	}
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->ed_ability[1][i] = Sys->ed_ability[0][i] ;
		Sys->ed_gauge[1][i] = Sys->ed_gauge[0][i] ;
	}
	if( Sys->cs_mode_flag == HOME_SURVIVAL ) Sys->timer_type = 2 ;
	else if( Sys->cs_mode_flag == HOME_TRAINING ) Sys->timer_type = 3 ;
	else Sys->timer_type = CS_Option_Work.timer_level ;
	net_patch_init() ;
	if( Sys->cs_mode_flag == HOME_NETWORK ) net_rule_set( &net_rule_w ) ;
}

/****************************************************************/
/*			Every secret of the options opened					*/
/****************************************************************/
void CS_SecretOpen( void )
{
	chr_open_bit[0] = 0xffffffff ;
	chr_open_bit[1] = 0xffff ;
	CS_Option_Work.side_open = 1 ;
	CS_Option_Work.point_free = 1 ;
	CS_Option_Work.code_open = 1 ;
	CS_Option_Work.secret_flag = 3 ;
	CS_Option_Work.secret_stage = 3 ;
}

/****************************************************************/
/*			In a network game, a member's colours to send: its	*/
/*			character's edited ones, or none					*/
/****************************************************************/
void net_col_set( int side, int no, int col )
{
	PLAYER_WORK *pl ;
	Uint16 *d, *s ;
	int i ;

	if( Sys->cs_mode_flag != HOME_NETWORK ) return ;
	d = &member_col[side * 3 + no][0] ;
	pl = &player_work[side] ;
	if( col < 8 ){
		for( i = 0 ; i < 16 ; i ++ ) *d++ = 0x8000 ;
	}
	else {
		s = EditColor[pl->pl_type] ;
		for( i = 0 ; i < 16 ; i ++ ) *d++ = *s++ ;
	}
}

/****************************************************************/
/*			In a network game of single matches, the first		*/
/*			member's colours given to the others				*/
/****************************************************************/
void net_col_copy( Sint32 side )
{
	Uint16 *d, *s ;
	int i ;

	if( Sys->cs_mode_flag != HOME_NETWORK || Sys->battle_type != BATTLE_SINGLE ) return ;
	d = member_col[side * 3 + 1] ;
	s = member_col[side * 3] ;
	for( i = 0 ; i < 16 ; i ++ ) *d++ = *s++ ;
	s = member_col[side * 3] ;
	for( i = 0 ; i < 16 ; i ++ ) *d++ = *s++ ;
}

/****************************************************************/
/*			In a network game, this side's members' colours		*/
/*			sent with the keys, and the other's received		*/
/****************************************************************/
void trading_data_set( void )
{
	if( Sys->cs_mode_flag != HOME_NETWORK ) return ;
	if( USER_PL_ID == 0 ){
		net_word_left = 96 ;
		net_word_send_p = member_col[0] ;
		net_word_recv_p = member_col[3] ;
	}
	else {
		net_word_left = 96 ;
		net_word_send_p = member_col[3] ;
		net_word_recv_p = member_col[0] ;
	}
}

/****************************************************************/
/*			A file's data taken: 0 every secret opened, 1 a		*/
/*			replay												*/
/****************************************************************/
void download_data_set( int kind, void *data )
{
	switch( kind ){
	case 0 :
		CS_SecretOpen() ;
		break ;
	case 1 :
		memcpy( &ReplayWork, data, sizeof( ReplayWork ) ) ;
		break ;
	}
}

/****************************************************************/
/*			This side's data for a network game: its messages,	*/
/*			names, characters, buttons and grooves				*/
/****************************************************************/
void set_net_vsconf( void *data )
{
	NET_DATA *p = data ;

	CS_net_vsconf = p ;
	memcpy( p->msg, quick_msg, sizeof( p->msg ) ) ;
	memcpy( p->name, PlayerName, sizeof( p->name ) ) ;
	p->col_open[0] = col_open_bit[0] ;
	p->col_open[1] = col_open_bit[1] ;
	p->chr_open[0] = chr_open_bit[0] ;
	p->chr_open[1] = chr_open_bit[1] ;
	p->key = CS_Option_Work.key_conf[0] ;
	p->edit_groove[0] = CS_Groove_Work[0] ;
	p->edit_groove[1] = CS_Groove_Work[1] ;
	if( CS_Option_Work.edit_groove_flag ){
		p->edit_groove[0].point_free = 2 ;
		p->edit_groove[1].point_free = 2 ;
	}
	p->stage_open = CS_Option_Work.secret_stage ;
}

/****************************************************************/
/*			The other side's data in a network game				*/
/****************************************************************/
void get_net_vsconf( void *data )
{
	CS_net_vsconf = data ;
}

/****************************************************************/
/*			The network game's rules at first, played			*/
/****************************************************************/
void net_rule_default( void *data )
{
	NET_RULE *rule = data, *p ;

	p = &net_rule_w ;
	CS_net_rule = p ;
	rule->damage_level = 1 ;
	rule->time_speed = 1 ;
	rule->round_time_no = 2 ;
	rule->game_speed = 2 ;
	rule->gauge_mode = 0 ;
	rule->same_char = 0 ;
	rule->ex_col_flag = 0 ;
	rule->edit_groove_flag = 0 ;
	rule->quick_msg_flag = 0 ;
	rule->member_num = 0 ;
	rule->round_win_max = 0 ;
	rule->groove_enable = 0 ;
	rule->member_ratio = 0 ;
	rule->game_max = 0 ;
	rule->net_single = 0 ;
	rule->net_no_record = 0 ;
	rule->unk_1a[0] = 0 ;
	rule->unk_1a[1] = 11 ;
	rule->unk_1a[2] = 7 ;
	rule->unk_1a[3] = 16 ;
	rule->unk_1a[4] = 28 ;
	rule->unk_1a[5] = 40 ;
	rule->char_enable[0] = 0xffffffff ;
	rule->char_enable[1] = 0x9fff ;
	rule->char_open[0] = 0xffffffff ;
	rule->char_open[1] = 0x9fff ;
	*p = *rule ;
}

/****************************************************************/
/*			The network game's rules played, and copied into	*/
/*			Sys, with the other side's edited grooves			*/
/****************************************************************/
void net_rule_set( void *data )
{
	NET_RULE *rule, *p ;
	int i ;

	p = &net_rule_w ;
	rule = data ;
	*p = *rule ;
	CS_net_rule = p ;
	Sys->damage_level = rule->damage_level ;
	Sys->timer_level = rule->time_speed ;
	Sys->timer_type = rule->round_time_no ;
	Sys->turbo_mode = rule->game_speed ;
	Sys->same_char = rule->same_char ;
	Sys->ex_col_flag = rule->ex_col_flag ;
	Sys->edit_groove_flag = rule->edit_groove_flag ;
	Sys->quick_msg_flag = rule->quick_msg_flag ;
	Sys->pit_off_flag = 0 ;
	Sys->fix_mode = rule->member_num ;
	Sys->round_mode = rule->round_win_max ;
	Sys->groove_enable = rule->groove_enable ;
	Sys->member_ratio = rule->member_ratio ;
	Sys->battle_cnt = rule->game_max ;
	Sys->net_single = rule->net_single ;
	Sys->net_no_record = rule->net_no_record ;
	Sys->nando1 = 2 ;
	Sys->battle_type = BATTLE_RATIO ;
	if( Sys->fix_mode == 1 && Sys->round_mode != 0 ) Sys->battle_type = BATTLE_SINGLE ;
	if( Sys->fix_mode != 0 && Sys->round_mode == 0 ) Sys->battle_type = BATTLE_3ON3 ;
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->act_type[i] = 0 ;
		Sys->guard_type[i] = 0 ;
		Sys->super_type[i] = rule->gauge_mode ;
		Sys->life_type[i] = 0 ;
		Sys->sit_up_type[i] = 0 ;
		Sys->guard_gauge_mode[i] = 0 ;
	}
	Sys->secret_stage = CS_Option_Work.secret_stage | CS_net_vsconf->stage_open ;
	for( i = 0 ; i < 2 ; i ++ ) Sys->use_player[i] = ( chr_open_bit[i] | CS_net_vsconf->chr_open[i] | rule->char_open[i] ) & rule->char_enable[i] ;
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->ed_ability[1 - USER_PL_ID][i] = CS_net_vsconf->edit_groove[i].block | CS_net_vsconf->edit_groove[i].just << 1
		  | CS_net_vsconf->edit_groove[i].chain << 2 | CS_net_vsconf->edit_groove[i].air_chain << 3
		  | CS_net_vsconf->edit_groove[i].sp_cancel << 4 | CS_net_vsconf->edit_groove[i].nm_cancel << 5
		  | CS_net_vsconf->edit_groove[i].step << 6 | CS_net_vsconf->edit_groove[i].run << 7
		  | CS_net_vsconf->edit_groove[i].roll << 8 | CS_net_vsconf->edit_groove[i].dodge << 9
		  | CS_net_vsconf->edit_groove[i].gc_attack << 10 | CS_net_vsconf->edit_groove[i].gc_move << 11
		  | CS_net_vsconf->edit_groove[i].air_guard << 12 | CS_net_vsconf->edit_groove[i].small_jump << 13
		  | CS_net_vsconf->edit_groove[i].late_up << 14 | CS_net_vsconf->edit_groove[i].down_recover << 15 ;
		Sys->ed_gauge[1 - USER_PL_ID][i] = CS_net_vsconf->edit_groove[i].gauge ;
	}
}

/****************************************************************/
/*			The downloaded patches' version kept, and their		*/
/*			changes to memory made								*/
/****************************************************************/
void net_patch_start( void )
{
	Uint8 *p ;
	int n ;
	Uint32 adr, dat ;

	p = patch_buf ;
	Sys->patch_ver[0] = p[2] ;
	Sys->patch_ver[1] = p[3] ;
	p += ( p[0] << 8 ) + p[1] ;
	n = ( p[0] << 8 ) + p[1] ;
	if( !n ) return ;
	p += 2 ;
	for( n -= 2 ; n > 0 ; n -= 8 ){
		if( p[0] == 2 ){
#ifdef HOST_PORT
			adr = RAM_ADRS( 0x0C000000 ) + ( p[1] << 16 ) + ( p[2] << 8 ) + p[3] ;
#else
			adr = 0x8C000000 + ( p[1] << 16 ) + ( p[2] << 8 ) + p[3] ;
#endif
			dat = ( p[4] << 24 ) + ( p[5] << 16 ) + ( p[6] << 8 ) + p[7] ;
			*( Uint8 * )adr = dat ;
		}
	}
}

/****************************************************************/
/*			The patches the game uses: a replay's own while one	*/
/*			plays, else the downloaded ones						*/
/****************************************************************/
void net_patch_init( void )
{
	if( Sys->cs_mode_flag == HOME_REPLAY ){
		memcpy( patch_data, ReplayWork.patch_buff, sizeof( patch_data ) ) ;
		Sys->patch_ver_use[0] = patch_data[2] ;
		Sys->patch_ver_use[1] = patch_data[3] ;
	}
	else {
		memcpy( patch_data, patch_buf, sizeof( patch_data ) ) ;
		Sys->patch_ver_use[0] = Sys->patch_ver[0] ;
		Sys->patch_ver_use[1] = Sys->patch_ver[1] ;
	}
}

/****************************************************************/
/*			The patches' changes to character no's data			*/
/****************************************************************/
void net_patch_overlay_tbl( void *dat, Sint8 no )
{
	Uint8 *p ;
	int n ;
	Uint8 *dst ;

	p = patch_data ;
	n = ( p[0] << 8 ) + p[1] ;
	if( !n ) return ;
	p += 4 ;
	for( n -= 4 ; n > 0 ; n -= 6, p += 6 ){
		if( p[0] == 1 && p[1] == no ){
			dst = ( Uint8 * )dat + ( p[3] << 16 ) + ( p[4] << 8 ) + p[5] ;
			*dst = p[2] ;
		}
	}
}
#else
/****************************************************************/
/*			The settings copied into Sys						*/
/****************************************************************/
void CS_ConfigSet( void )
{
	Sys->sound_type = conf_stereo ;
	Sys->demo_sound = sys_flag->SoundFlag ;
	if( Sys->demo_sound && conf_demo_sound_half ) Sys->demo_sound = 2 ;
	Sys->continue_on = conf_cont_enable ;
	Sys->nando0 = conf_difficulty ;
	Sys->timer_type = 2 ;
	Sys->timer_level = conf_time_speed ;
	Sys->damage_level = conf_damage_level ;
	Sys->vms_mode = conf_vms_mode ;
	Sys->unk_41 = 0 ;
	Sys->turbo_mode = conf_game_speed ;
	Sys->event_flag = conf_event_flag ;
	Sys->here_disable = conf_no_challenge_flag ;
	switch( conf_battle_type ){
	case 0 :
		Sys->battle_type = BATTLE_RATIO ;
		break ;
	case 1 :
		Sys->battle_type = BATTLE_3ON3 ;
		break ;
	case 2 :
		Sys->battle_type = BATTLE_SINGLE ;
		break ;
	}
	Sys->pass_lv = conf_pass_lv ;
	Sys->pass_open = conf_pass_lv_get( Sys->pass_lv ) ;
	if( !Sys->pass_open ) Sys->battle_type = BATTLE_RATIO ;
#ifdef HOST_PORT
	if( host_match_type >= 0 ){
		if( host_match_type && !Sys->pass_open ) Sys->pass_open = 2 ;
		Sys->battle_type = host_match_type == 1 ? BATTLE_3ON3 : host_match_type == 2 ? BATTLE_SINGLE : BATTLE_RATIO ;
	}
#endif
	Sys->adjust_flag = 0 ;
}

/****************************************************************/
/*			The match's settings as a game starts: the teams'	*/
/*			sizes by its kind, and the speed					*/
/****************************************************************/
void CS_GameConfigSet( void )
{
	int i ;

#ifdef TARGET_US
	Sys->member_ratio = 0 ;
#endif
	if( Sys->battle_type == BATTLE_SINGLE ){
		Sys->round_mode = 2 ;
		Sys->fix_mode = 1 ;
#ifdef TARGET_US
		Sys->member_ratio = 2 ;
#endif
	}
	if( Sys->battle_type == BATTLE_3ON3 ){
		Sys->round_mode = 0 ;
		Sys->fix_mode = 3 ;
#ifdef TARGET_US
		Sys->member_ratio = 2 ;
#endif
	}
	Sys->easy_sel_flag = 0 ;
	Sys->easy_continue = 0 ;
	Sys->unk_134 = 0 ;
	Sys->pit_off_flag = 0 ;
	Sys->same_char = 0 ;
	Sys->edit_groove_flag = 0 ;
	Sys->ex_col_flag = 0 ;
	Sys->quick_msg_flag = 0 ;
	Sys->rebattle_flag = 0 ;
#ifdef TARGET_US
	Sys->secret_stage = 0 ;
#endif
	Sys->nando1 = Sys->nando0 ;
	Sys->turbo_speed = 0 ;
	if( Sys->turbo_mode == 1 ) Sys->turbo_speed = 3 ;
	if( Sys->turbo_mode == 2 ) Sys->turbo_speed = 5 ;
	if( Sys->turbo_mode == 3 ) Sys->turbo_speed = 6 ;
	if( Sys->turbo_mode == 4 ) Sys->turbo_speed = 7 ;
	Sys->training = 0 ;
	for( i = 0 ; i < 2 ; i ++ ){
		Sys->act_type[i] = 0 ;
		Sys->guard_type[i] = 0 ;
		Sys->super_type[i] = 0 ;
		Sys->life_type[i] = 0 ;
	}
	Sys->use_player[0] = 0x7fff7fff ;
	Sys->use_player[1] = 0x9fff ;
	Sys->col_player[0] = 0 ;
	Sys->col_player[1] = 0 ;
#ifdef HOST_PORT
	if( host_unlock ){	/* the two hidden characters and the two bosses, for this game only */
		Sys->use_player[0] = 0xffffffff ;
		Sys->use_player[1] = 0xffff ;
	}
#endif
}

void sys_conf_dummy_0( void ) {}
void sys_conf_dummy_1( void ) {}
void sys_conf_dummy_2( void ) {}
void sys_conf_dummy_3( void ) {}
void sys_conf_dummy_4( void ) {}
void sys_conf_dummy_5( void ) {}
void sys_conf_dummy_6( void ) {}
void sys_conf_dummy_7( void ) {}
#ifdef TARGET_US
void sys_conf_dummy_8( void ) {}
void sys_conf_dummy_9( void ) {}
void net_patch_overlay_tbl( void *dat, Sint8 no ) {}	/* the Dreamcast's patches: none here */
#endif

#endif
