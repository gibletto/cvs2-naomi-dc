/* The frame's drawing: the fight's models, sprites by priority, names and 2D lists, and the other
   scenes' work lists, each with its camera. */
#include "system.h"
#include "nl.h"
#include "work.h"
#include "scr.h"
#include "pl_work.h"

extern int sprintf( char *s, const char *fmt, ... ) ;
extern void *memcpy( void *s1, const void *s2, unsigned long n ) ;
extern char *strncpy( char *s1, const char *s2, unsigned long n ) ;
extern unsigned long strlen( const char *s ) ;
extern void box_disp( Uint32 col ) ;	/* the screen covered in a colour */

#ifdef TARGET_DC
extern Sint8 pl_name_code[][8] ;	/* each character's name, coded */
#else
extern char pl_name_jpn[][8] ;	/* each character's name: in Japan, and elsewhere */
extern char pl_name_etc[][8] ;
#endif

/* a fighter's name written out, for name_disp */
typedef struct {
	char	str[32] ;
} PL_NAME ;

static void disp_mode_set( void ) ;
static void game_obj_disp( void ) ;
static void game_front_disp( void ) ;
static void game_back_disp( void ) ;
static void list_disp( Uint8 list ) ;
#ifdef TARGET_DC
static void list_disp2( Uint8 list ) ;
#endif
static void prio_disp( void ) ;
static void name_disp( void ) ;


#ifdef HOST_PORT
/*==============================================================*/
/*			The boxes the hit checks use, drawn over the fight		*/
/*			(F1's SHOW HITBOXES): the body boxes (head, body and	*/
/*			foot) green, the push box blue, an attack's box red,	*/
/*			each from the same box tables as hit.c and placed with	*/
/*			the same projection as the sprites (spr_pos_get).		*/
/*			Nothing in the game reads or changes by it.			*/
/*==============================================================*/
#define HITBOX_MAX 64
#define HITBOX_HURT_FILL	0x5030e060
#define HITBOX_HURT_LINE	0xff60ff90
#define HITBOX_PUSH_FILL	0x403060ff
#define HITBOX_PUSH_LINE	0xff70a0ff
#define HITBOX_ATCK_FILL	0x60ff2020
#define HITBOX_ATCK_LINE	0xffff5050

typedef struct {
	Float	x0, y0, x1, y1 ;
	Uint32	fill, line ;
} HITBOX_QUAD ;

static HITBOX_QUAD hitbox_quad_tbl[HITBOX_MAX] ;
static int hitbox_quad_num ;

/* box b of w's, in screen pixels, kept to draw */
static void hitbox_add( PLAYER_WORK *w, HIT_BOX *b, Uint32 fill, Uint32 line )
{
	Float ax, ay, bx, by, z ;
	Sint16 cx, cy ;
	HITBOX_QUAD *q ;

	if( hitbox_quad_num >= HITBOX_MAX ) return ;
	cx = w->xyz.x.w.h + ( w->chr_dir ? -b->atari_dx : b->atari_dx ) ;
	cy = w->xyz.y.w.h + b->atari_dy ;
#ifdef TARGET_DC
	nlScreenPoint( ( cx - b->atari_lx ) * 1.625f + CS_Adjust_X, ( cy - b->atari_ly ) * 2.0f + CS_Adjust_Y, -1.0f, &ax, &ay, &z ) ;
	nlScreenPoint( ( cx + b->atari_lx ) * 1.625f + CS_Adjust_X, ( cy + b->atari_ly ) * 2.0f + CS_Adjust_Y, -1.0f, &bx, &by, &z ) ;
#else
	nlScreenPoint( ( cx - b->atari_lx ) * 1.625f, ( cy - b->atari_ly ) * 2.0f, -1.0f, &ax, &ay, &z ) ;
	nlScreenPoint( ( cx + b->atari_lx ) * 1.625f, ( cy + b->atari_ly ) * 2.0f, -1.0f, &bx, &by, &z ) ;
#endif
	q = &hitbox_quad_tbl[hitbox_quad_num ++] ;
	q->x0 = ax < bx ? ax : bx ;
	q->x1 = ax < bx ? bx : ax ;
	q->y0 = ay < by ? ay : by ;
	q->y1 = ay < by ? by : ay ;
	q->fill = fill ;
	q->line = line ;
}

/* a work's boxes: its body and push boxes (a fighter's) and its attack's, if it can hit now */
static void hitbox_work( PLAYER_WORK *w, int body )
{
	FRAME_BOX *pat = w->pat_tbl_ptr ;

	if( !w->be_flag ) return ;
	if( body && pat ){
		if( pat->head && w->head_tbl_ptr ) hitbox_add( w, &w->head_tbl_ptr[pat->head], HITBOX_HURT_FILL, HITBOX_HURT_LINE ) ;
		if( pat->body && w->body_tbl_ptr ) hitbox_add( w, &w->body_tbl_ptr[pat->body], HITBOX_HURT_FILL, HITBOX_HURT_LINE ) ;
		if( pat->foot && w->foot_tbl_ptr ) hitbox_add( w, &w->foot_tbl_ptr[pat->foot], HITBOX_HURT_FILL, HITBOX_HURT_LINE ) ;
		if( pat->oshi && w->oshi_tbl_ptr ) hitbox_add( w, &w->oshi_tbl_ptr[pat->oshi], HITBOX_PUSH_FILL, HITBOX_PUSH_LINE ) ;
	}
	if( w->code_ptr && w->code_ptr->atck_no != 0 && w->atck_tbl_ptr && w->be_flag == 1 && w->no_hit_flag == 0 ){
		hitbox_add( w, &w->atck_tbl_ptr[w->code_ptr->atck_no].box, HITBOX_ATCK_FILL, HITBOX_ATCK_LINE ) ;
	}
}

/* a filled quad from (x0, y0) to (x1, y1), in colour col */
static void hitbox_fill( Float x0, Float y0, Float x1, Float y1, Uint32 col )
{
	NLVERTEX00 v[4] ;
	int i ;

	v[0].x = x0 ; v[0].y = y0 ;
	v[1].x = x0 ; v[1].y = y1 ;
	v[2].x = x1 ; v[2].y = y0 ;
	v[3].x = x1 ; v[3].y = y1 ;
	for( i = 0 ; i < 4 ; i ++ ){
		v[i].z = 0.1f ;
		v[i].col = col ;
	}
	nlDispStripTrnsl( 4, v ) ;
}

static void hitbox_disp( void )
{
	PLAYER_WORK *w ;
	HITBOX_QUAD *q ;
	int i ;

	hitbox_quad_num = 0 ;
	cam_matrix_set( 0 ) ;
	nlMakeModelViewProjectMatrix( 640.0f, 480.0f ) ;
	for( i = 0 ; i < 2 ; i ++ ) hitbox_work( &player_work[i], 1 ) ;
	for( w = Hitck_chain_top[0] ; w ; w = w->work_next ) hitbox_work( w, 0 ) ;
	if( !hitbox_quad_num ) return ;
	disp_mode_set() ;
	scr_2d_matrix_set() ;
	nlDispStripCoordMode( 0 ) ;
	nlSetCommonTextureOffset( 0 ) ;
	for( i = 0 ; i < hitbox_quad_num ; i ++ ){
		q = &hitbox_quad_tbl[i] ;
		hitbox_fill( q->x0, q->y0, q->x1, q->y1, q->fill ) ;
		hitbox_fill( q->x0, q->y0, q->x1, q->y0 + 2.0f, q->line ) ;		/* top */
		hitbox_fill( q->x0, q->y1 - 2.0f, q->x1, q->y1, q->line ) ;		/* bottom */
		hitbox_fill( q->x0, q->y0, q->x0 + 2.0f, q->y1, q->line ) ;		/* left */
		hitbox_fill( q->x1 - 2.0f, q->y0, q->x1, q->y1, q->line ) ;		/* right */
	}
}

/*==============================================================*/
/*			The frame data readout (F1's SHOW FRAME DATA):		*/
/*			measured as the fight runs, in the ticks the game	*/
/*			moves (a hit stop, a super's stop and a slow-down	*/
/*			are not counted). A move runs from the tick a		*/
/*			fighter leaves its free moves to the one it is back	*/
/*			in them. Startup is the tick its attack box first	*/
/*			shows, active the ticks it shows, recovery the		*/
/*			rest. After an attack meets, advantage is the ticks	*/
/*			the other side takes to be free again less the		*/
/*			attacker's: + is the attacker's. Nothing in the		*/
/*			game reads or changes by it.						*/
/*==============================================================*/
typedef struct {
	char startup[16], active[40] ;	/* as the wiki writes them: 4:4, and 8(17)31 for hits with gaps */
	int recovery, total ;
} FD_SHOWN ;

typedef struct {
	void	*start_code ;	/* the frame its attack first shows */
	int	touched ;		/* its move has met */
	int	busy ;			/* in a move that began from its free moves */
	int	startup, active, recovery ;
	int	flash ;			/* the ticks of startup before its super's stop, or -1 */
	int	seg[12], nseg, gap ;	/* its attack's runs of ticks: active, gap, active ... and the gap now */
	int	stun_block, stun_age ;	/* the reaction it is in is a guard's */
	int	hit_prev ;		/* its hit_flag the tick before */
	int	pend ;			/* an attack has met: the advantage is being timed */
	int	att_free, def_free ;	/* the ticks the attacker and the other side were free again, or -1 */
	int	def_out ;		/* the other side has been out of its free moves since */
	int	state ;			/* this tick's state for the bar */
	int	pend_t ;		/* the tick it met */
	int	has_last ;
	int	conn_ok ;		/* the move met, and what it measured then differs from the move's own */
	FD_SHOWN conn ;		/* a move has been measured */
	FD_SHOWN last ;		/* the last move's frames */
	int	stun ;			/* the ticks the other side was held after the last attack met */
	int	adv_ok, adv, adv_guard ;	/* the last advantage, and whether it was guarded */
} FRAMEDATA ;

/* a move that connects loses its last active frames and so reads short: where the same move (by the frame its attack first shows) has
   been seen not to connect, its frames are those */
#define FD_KNOWN 24
static struct {
	void *code ;
	FD_SHOWN shown ;
} framedata_known[2][FD_KNOWN] ;
static int framedata_known_num[2] ;

static FRAMEDATA framedata_tbl[2] ;
static int framedata_clock ;

/* the bar: each tick's state of each side, the newest last */
#define FBAR 74
#define FD_KNOCKDOWN 40	/* a stun longer than any plain hit's or guard's */
enum { FB_IDLE, FB_AIR, FB_STARTUP, FB_ACTIVE, FB_RECOVERY, FB_STUN, FB_BLOCK, FB_INVINCIBLE = 0x80 } ;
static Uint8 framedata_bar[2][FBAR] ;
static int framedata_quiet ;	/* the ticks since either side was out of its free moves */

/* standing, crouching down or up, walking, crouching, guarding (its stance, once the hit's reaction is over) */
static int framedata_free( PLAYER_WORK *w )
{
	return w->routine_0 == 1 && w->routine_1 == 0 && ( w->routine_2 == 0 || w->routine_2 == 1 || w->routine_2 == 2 || w->routine_2 == 4 || w->routine_2 == 6 ) ;
}

static int framedata_live( PLAYER_WORK *w ) ;

/* in a move: out of the free moves, or an attack flagged or showing its box (a standing or crouching normal runs inside them) */
static int framedata_moving( PLAYER_WORK *w )
{
	return !framedata_free( w ) || w->pl_atck_flag || framedata_live( w ) ;
}

static int framedata_live( PLAYER_WORK *w )
{
	return w->code_ptr && w->code_ptr->atck_no != 0 && w->be_flag == 1 ;	/* the frame carries an attack, hit or not yet */
}

/* one tick of a move: startup till its attack first shows, then its runs of active ticks and the gaps between them */
static void framedata_count( FRAMEDATA *f, PLAYER_WORK *w )
{
	if( framedata_live( w ) ){
		if( f->active == 0 ) f->start_code = w->code_ptr ;	/* the frame its attack first shows: the same each time it is thrown */
		if( f->nseg < 11 ){
			if( f->nseg == 0 ) f->seg[f->nseg ++] = 1 ;
			else if( f->gap > 0 ){
				f->seg[f->nseg ++] = f->gap ;
				if( f->nseg < 12 ) f->seg[f->nseg ++] = 1 ;
			} else f->seg[f->nseg - 1] ++ ;
		}
		f->gap = 0 ;
		f->active ++ ;
	} else if( f->active == 0 ){
		f->startup ++ ;
	} else {
		f->recovery ++ ;
		f->gap ++ ;
	}
}

/* once a game tick, after the fighters have moved */
void framedata_move( void )
{
	int s ;
	FRAMEDATA *f ;
	PLAYER_WORK *w, *v ;

	if( Sys->slow_busy_flag ) return ;
	if( player_work[0].pl_special_req | player_work[1].pl_special_req ){
		/* a super's flash is not counted: the startup so far is the part before it */
		for( s = 0 ; s < 2 ; s ++ ){
			FRAMEDATA *g = &framedata_tbl[s] ;
			if( player_work[s].pl_special_req && g->busy ){
				if( g->flash < 0 ) g->flash = g->startup ;
			}
		}
		return ;
	}
	if( ( player_work[0].hs_timer || player_work[0].hs_timer2 ) && ( player_work[1].hs_timer || player_work[1].hs_timer2 ) ) return ;	/* a hit's stop holds both */
	framedata_clock ++ ;
	for( s = 0 ; s < 2 ; s ++ ){
		w = &player_work[s] ;
		v = &player_work[s ^ 1] ;
		f = &framedata_tbl[s] ;
		if( !w->be_flag ) continue ;
		if( w->hs_timer || w->hs_timer2 ) continue ;	/* only this side held (a super's flash holds the other): its moves go on */
		if( !f->busy && w->routine_0 == 1 && w->routine_1 == 0 && framedata_moving( w ) && ( w->routine_2 != 3 || w->pl_atck_flag ) ){	/* a jump (routine_2 3) is a move only once its attack is set */
			f->busy = 1 ;
			f->start_code = NULL ;
			f->touched = 0 ;
			f->startup = f->active = f->recovery = 0 ;
			f->flash = -1 ;
			f->nseg = f->gap = 0 ;
			if( !f->pend ) f->adv_ok = 0 ;	/* the last move's advantage is not this one's */
			if( f->att_free < 0 ) f->pend = 0 ;	/* a new move before the other side was timed: that one goes on */
		}
		if( f->busy ){
			if( w->routine_0 != 1 || w->routine_1 != 0 ){
				f->busy = 0 ;	/* hit out of it */
			} else if( !framedata_moving( w ) ){
				f->busy = 0 ;
				if( f->active ){
					FD_SHOWN now ;
					int k, n, sum = f->startup + f->gap + 1 ;
					if( f->flash >= 0 ) sprintf( now.startup, "%d:%d", f->flash, f->startup - f->flash ) ;
					else sprintf( now.startup, "%d", f->startup ) ;
					n = 0 ;
					for( k = 0 ; k < f->nseg ; k ++ ){
						sum += f->seg[k] ;
						n += sprintf( now.active + n, k & 1 ? "(%d)" : "%d", f->seg[k] ) ;
					}
					now.recovery = f->gap + 1 ;	/* the tick it is back in its free moves is the last of its recovery */
					now.total = sum ;
					f->last = now ;
					f->has_last = 1 ;
					for( k = 0 ; k < framedata_known_num[s] && framedata_known[s][k].code != f->start_code ; k ++ ) ;
					if( !f->touched ){
						if( k == framedata_known_num[s] && k < FD_KNOWN ) framedata_known_num[s] ++ ;
						if( k < FD_KNOWN ){
							framedata_known[s][k].code = f->start_code ;
							framedata_known[s][k].shown = now ;
						}
					}
					f->conn_ok = 0 ;
					if( f->touched && k < framedata_known_num[s] ){
						f->conn = now ;
						f->last = framedata_known[s][k].shown ;
						f->conn_ok = strcmp( now.active, f->last.active ) != 0 || now.recovery != f->last.recovery || now.total != f->last.total ;	/* a hit's stop cuts the count short */
					}
				}
				if( f->pend && f->att_free < 0 ) f->att_free = framedata_clock + 1 ;
			} else {
				framedata_count( f, w ) ;
			}
			if( f->busy && f->hit_prev == 0 && w->hit_flag != 0 ){
				f->pend = 1 ;
				f->touched = 1 ;
				f->pend_t = framedata_clock ;
				f->att_free = f->def_free = -1 ;
				f->def_out = 0 ;
				f->adv_guard = 0 ;
				f->adv_ok = 0 ;
			}
		}
		f->hit_prev = w->hit_flag ;
		if( w->routine_1 != 1 && w->routine_1 != 3 ) f->stun_block = 0 ;
		else if( f->stun_age ++ < 2 ) f->stun_block = w->guard_buff != 0 ;	/* a reaction's first ticks say whether it was a guard */
		if( w->routine_1 != 1 && w->routine_1 != 3 ) f->stun_age = 0 ;
		f->state = w->routine_0 != 1 ? FB_IDLE
		         : w->routine_1 == 1 || w->routine_1 == 3 ? ( f->stun_block ? FB_BLOCK : FB_STUN )
		         : w->routine_1 != 0 ? FB_IDLE
		         : f->busy ? ( framedata_live( w ) ? FB_ACTIVE : f->active == 0 ? FB_STARTUP : FB_RECOVERY )
		         : !framedata_moving( w ) ? FB_IDLE
		         : FB_AIR ;
		if( w->muteki_flag || w->muteki_timer > 0 || w->hit_muteki_timer > 0 ) f->state |= FB_INVINCIBLE ;
		if( f->pend ){
			if( v->guard_buff ) f->adv_guard = 1 ;
			if( framedata_moving( v ) ) f->def_out = 1 ;
			else if( f->def_out && f->def_free < 0 ) f->def_free = framedata_clock ;
			if( f->att_free >= 0 && f->def_free >= 0 ){
				f->adv = f->def_free - f->att_free ;
				f->stun = f->def_free - f->pend_t ;
				f->adv_ok = 1 ;
				f->pend = 0 ;
			} else if( framedata_clock - f->pend_t > 240 ){
				f->pend = 0 ;
			}
		}
	}
	if( ( framedata_tbl[0].state & 0x7f ) != FB_IDLE || ( framedata_tbl[1].state & 0x7f ) != FB_IDLE ) framedata_quiet = 0 ;
	else framedata_quiet ++ ;
	if( framedata_quiet < FBAR ){
		for( s = 0 ; s < 2 ; s ++ ){
			int k ;
			for( k = 0 ; k < FBAR - 1 ; k ++ ) framedata_bar[s][k] = framedata_bar[s][k + 1] ;
			framedata_bar[s][FBAR - 1] = framedata_tbl[s].state ;
		}
	}
}

static void framedata_disp( void )
{
	static const Uint32 col[7] = { 0x40404040, 0xa0707080, 0xff30c030, 0xffe03030, 0xff3070e0, 0xffe0c030, 0xffff9020 } ;
	int s, k ;
	FRAMEDATA *f ;
	Float x0, y0 ;

	disp_mode_set() ;
	scr_2d_matrix_set() ;
	nlDispStripCoordMode( 0 ) ;
	nlSetCommonTextureOffset( 0 ) ;
	hitbox_fill( 58.0f, 411.0f, 582.0f, 436.0f, 0xa0000000 ) ;	/* behind the words too: they are read on bright stages */
	for( s = 0 ; s < 2 ; s ++ ){
		y0 = 413.0f + s * 11.0f ;
		for( k = 0 ; k < FBAR ; k ++ ){
			x0 = 62.0f + k * 7.0f ;
			hitbox_fill( x0, y0, x0 + 6.0f, y0 + 9.0f, col[framedata_bar[s][k] & 0x7f] ) ;
			if( framedata_bar[s][k] & FB_INVINCIBLE ) hitbox_fill( x0, y0, x0 + 6.0f, y0 + 2.0f, 0xffffffff ) ;
		}
	}
	for( s = 0 ; s < 2 ; s ++ ){
		char lab[10][20], val[10][24] ;
		int k, n = 0, left = s ? 41 : 8 ;	/* the labels' column, one past the box's edge; the numbers' column is 9 on, just past the longest label */
		f = &framedata_tbl[s] ;
		sprintf( lab[n], "P%d", s + 1 ) ;
		val[n ++][0] = 0 ;
		if( f->has_last ){
			sprintf( lab[n], "STARTUP" ) ; sprintf( val[n ++], "%s", f->last.startup ) ;
			sprintf( lab[n], "ACTIVE" ) ; sprintf( val[n ++], "%s", f->last.active ) ;
			sprintf( lab[n], "RECOVERY" ) ; sprintf( val[n ++], "%d", f->last.recovery ) ;
			sprintf( lab[n], "TOTAL" ) ; sprintf( val[n ++], "%d", f->last.total ) ;
			if( f->conn_ok ){
				sprintf( lab[n], "CNT ACT" ) ; sprintf( val[n ++], "%s", f->conn.active ) ;
				sprintf( lab[n], "CNT R/T" ) ; sprintf( val[n ++], "%d/%d", f->conn.recovery, f->conn.total ) ;
			}
			if( f->adv_ok && f->stun > FD_KNOCKDOWN ){
				sprintf( lab[n], "ADV %s", f->adv_guard ? "BLK" : "HIT" ) ; sprintf( val[n ++], "KD" ) ;	/* knocked down or juggled: the wait is for the get-up, not an advantage */
			} else if( f->adv_ok ){
				sprintf( lab[n], "ADV %s", f->adv_guard ? "BLK" : "HIT" ) ; sprintf( val[n ++], "%+d", f->adv ) ;
				sprintf( lab[n], "%s STUN", f->adv_guard ? "BLK" : "HIT" ) ; sprintf( val[n ++], "%d", f->stun ) ;
			} else {
				sprintf( lab[n], "ADV" ) ; sprintf( val[n ++], "--" ) ;	/* it touched nothing */
			}
		}
		/* each side's box over its half of the bar: the labels down its left, the numbers in a second column, 9 cells on */
		hitbox_fill( s ? 322.0f : 58.0f, 333.0f, s ? 582.0f : 318.0f, 410.0f, 0xa0000000 ) ;
		for( k = 0 ; k < n ; k ++ ){
			nlLocate( left, 42 + k ) ;
			nlPrintColor( k == 0 ? 0xffa0a0a0 : 0xffffffa0 ) ;
			nlPrintf( "%s", lab[k] ) ;
			if( val[k][0] ){
				nlLocate( left + 9, 42 + k ) ;
				nlPrintColor( 0xffffffff ) ;
				if( strlen( val[k] ) > 22 ) strcpy( val[k] + 21, ">" ) ;	/* never into the other side's box: 23 cells from the numbers' column to its edge, a cell more than the longest ACTIVE seen (21 characters, 2(4) five times and a 1) */
				nlPrintf( "%s", val[k] ) ;
			}
		}
	}
}

/*==============================================================*/
/*			The input history (F1's SHOW INPUTS): each side's	*/
/*			stick (as a keypad number, 6 toward the opponent)	*/
/*			and buttons for every tick the game moves in, the	*/
/*			newest at the top, scrolling down as it goes.		*/
/*			Read from the same switches the fighters read.		*/
/*==============================================================*/
#define INPUT_ROWS 16
#define INPUT_PITCH 16.0f

static Uint16 input_tbl[2][INPUT_ROWS] ;
extern int host_icon_has( int id ) ;	/* the glyphs the host loaded (glyphs/, by id: 0 to 7 the stick from up, clockwise; 8 to 10 the punches; 11 to 13 the kicks) */
extern void host_icon_draw( int id, int cx, int cy ) ;

/* once a game tick */
void inputs_move( void )
{
	int s, i ;

	if( Sys->slow_busy_flag ) return ;
	for( s = 0 ; s < 2 ; s ++ ){
		if( !player_work[s].be_flag || !player_work[s].sw_buff ) continue ;
		for( i = INPUT_ROWS - 1 ; i > 0 ; i -- ) input_tbl[s][i] = input_tbl[s][i - 1] ;
		input_tbl[s][0] = player_work[s].sw_buff->new ;
	}
}

/* a convex polygon of n points (as nlDispStripTrnsl takes it: zigzag from the first) in colour col */
static void inputs_poly( const Float *px, const Float *py, int n, Float z, Uint32 col )
{
	NLVERTEX00 v[12] ;
	int i, a = 0, b = n - 1, k = 0 ;

	if( n > 12 ) return ;
	while( k < n ){
		i = ( k & 1 ) ? b -- : a ++ ;
		v[k].x = px[i] ; v[k].y = py[i] ; v[k].z = z ; v[k].col = col ;
		k ++ ;
	}
	nlDispStripTrnsl( n, v ) ;
}

/* a shape with its first corner's offset (ox, oy) from its middle, turned by quarter-turns of 45 degrees */
static void inputs_turn( Float *x, Float *y, int steps )
{
	static const Float c[8] = { 1.0f, 0.70711f, 0.0f, -0.70711f, -1.0f, -0.70711f, 0.0f, 0.70711f } ;
	static const Float s[8] = { 0.0f, 0.70711f, 1.0f, 0.70711f, 0.0f, -0.70711f, -1.0f, -0.70711f } ;
	Float tx = *x * c[steps & 7] - *y * s[steps & 7] ;
	Float ty = *x * s[steps & 7] + *y * c[steps & 7] ;
	*x = tx ;
	*y = ty ;
}

/* an arrow at (cx, cy) pointing in step 0 (up) to 7 (clockwise, by 45 degrees), r pixels across: white, with a black edge */
static void inputs_arrow( Float cx, Float cy, int step, Float r )
{
	int pass, i ;
	Float px[4], py[4], e ;

	for( pass = 0 ; pass < 2 ; pass ++ ){
		e = pass == 0 ? 1.5f : 0.0f ;
		/* the head */
		px[0] = 0.0f ; py[0] = -r - e * 1.4f ;
		px[1] = -r * 0.95f - e * 1.4f ; py[1] = 0.0f + e * 0.6f ;
		px[2] = r * 0.95f + e * 1.4f ; py[2] = 0.0f + e * 0.6f ;
		for( i = 0 ; i < 3 ; i ++ ){
			inputs_turn( &px[i], &py[i], step ) ;
			px[i] += cx ; py[i] += cy ;
		}
		inputs_poly( px, py, 3, pass == 0 ? 0.11f : 0.10f, pass == 0 ? 0xff000000 : 0xffffffff ) ;
		/* the shaft */
		px[0] = -r * 0.36f - e ; py[0] = 0.0f ;
		px[1] = r * 0.36f + e ; py[1] = 0.0f ;
		px[2] = r * 0.36f + e ; py[2] = r * 0.95f + e ;
		px[3] = -r * 0.36f - e ; py[3] = r * 0.95f + e ;
		for( i = 0 ; i < 4 ; i ++ ){
			inputs_turn( &px[i], &py[i], step ) ;
			px[i] += cx ; py[i] += cy ;
		}
		inputs_poly( px, py, 4, pass == 0 ? 0.11f : 0.10f, pass == 0 ? 0xff000000 : 0xffffffff ) ;
	}
}

/* a button at (cx, cy): a round badge for a punch, a diamond for a kick, blue light, yellow medium and red heavy */
static void inputs_button( Float cx, Float cy, int kick, int strength )
{
	static const Uint32 col[3] = { 0xff30b0ff, 0xffffe030, 0xffff3030 } ;
	static const Float cs[8] = { 1.0f, 0.70711f, 0.0f, -0.70711f, -1.0f, -0.70711f, 0.0f, 0.70711f } ;
	Float px[8], py[8], r ;
	int i, n = kick ? 4 : 8, pass ;

	for( pass = 0 ; pass < 2 ; pass ++ ){
		r = ( kick ? 7.5f : 6.0f ) + ( pass == 0 ? 1.5f : 0.0f ) ;
		for( i = 0 ; i < n ; i ++ ){
			int st = kick ? i * 2 : i ;
			px[i] = cx + r * cs[( st + 2 ) & 7] ;
			py[i] = cy + r * cs[st & 7] ;
		}
		inputs_poly( px, py, n, pass == 0 ? 0.11f : 0.10f, pass == 0 ? 0xff000000 : col[strength] ) ;
	}
}

static void inputs_disp( void )
{
	static const Uint16 pk[3] = { KEY_LP, KEY_MP, KEY_HP } ;
	static const Uint16 kk[3] = { KEY_LK, KEY_MK, KEY_HK } ;
	int s, i, b, x, y, steps ;
	Uint16 k ;
	Float cx, cy, bx ;

	disp_mode_set() ;
	scr_2d_matrix_set() ;
	nlDispStripCoordMode( 0 ) ;
	nlSetCommonTextureOffset( 0 ) ;
	for( s = 0 ; s < 2 ; s ++ ){
		for( i = 0 ; i < INPUT_ROWS ; i ++ ){
			k = input_tbl[s][i] ;
			cy = 150.0f + i * INPUT_PITCH ;
			cx = s ? 640.0f - 112.0f : 18.0f ;
			x = ( k & KEY_RIGHT ) ? 1 : ( k & KEY_LEFT ) ? -1 : 0 ;
			y = ( k & KEY_DOWN ) ? 1 : ( k & KEY_UP ) ? -1 : 0 ;
			if( x || y ){
				steps = y < 0 ? ( x > 0 ? 1 : x < 0 ? 7 : 0 ) : y > 0 ? ( x > 0 ? 3 : x < 0 ? 5 : 4 ) : ( x > 0 ? 2 : 6 ) ;
				if( host_icon_has( steps ) ) host_icon_draw( steps, (int)cx, (int)cy ) ;
				else inputs_arrow( cx, cy, steps, 6.5f ) ;
			}
			bx = cx + 20.0f ;
			for( b = 0 ; b < 3 ; b ++ ) if( k & pk[b] ){
				if( host_icon_has( 8 + b ) ) host_icon_draw( 8 + b, (int)bx, (int)cy ) ; else inputs_button( bx, cy, 0, b ) ;
				bx += 15.0f ;
			}
			for( b = 0 ; b < 3 ; b ++ ) if( k & kk[b] ){
				if( host_icon_has( 11 + b ) ) host_icon_draw( 11 + b, (int)bx, (int)cy ) ; else inputs_button( bx, cy, 1, b ) ;
				bx += 17.0f ;
			}
		}
	}
}
#endif

/****************************************************************/
/*			The fight's frame drawn								*/
/****************************************************************/
void game_disp( void )
{
	obj_amb_set( 1.0f ) ;
	game_obj_disp() ;
	game_back_disp() ;
	obj_dummy( 0 ) ;
	name_disp() ;
	net_msg_disp() ;
	prio_disp() ;
	obj_dummy( 1 ) ;
	game_front_disp() ;
#ifdef HOST_PORT
	if( host_hitboxes ) hitbox_disp() ;
	if( host_inputs ) inputs_disp() ;
	if( host_framedata ) framedata_disp() ;	/* last: its boxes go over the input history */
#endif
	char_cache_move( &char_data[0] ) ;
	char_cache_move( &char_data[1] ) ;
}

/*==============================================================*/
/*			The models' light and blending						*/
/*==============================================================*/
static void disp_mode_set( void )
{
	obj_amb_set( 1.0f ) ;
	obj_dummy( 1 ) ;
	obj_trnsl_mode( 4, 5 ) ;
}

/****************************************************************/
/*			A scene's lists drawn: list 8 in 2D					*/
/****************************************************************/
void scene_disp_f( void )
{
	disp_mode_set() ;
	scr_2d_matrix_set2() ;
	list_disp( 8 ) ;
}

/****************************************************************/
/*			List 5 in 2D										*/
/****************************************************************/
void scene_disp_e( void )
{
	disp_mode_set() ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

/****************************************************************/
/*			List 5 in 2D, 3 and 4 with cameras 0 and 1, and 6	*/
/*			in 2D												*/
/****************************************************************/
void scene_disp_c( void )
{
	disp_mode_set() ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
	cam_matrix_set3( 0 ) ;
	list_disp( 3 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp( 4 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 6 ) ;
}

/****************************************************************/
/*			List 5 in 2D, 7 with camera 0, and 6 in 2D (on the	*/
/*			Dreamcast 7 first, then 5 and 6 in 2D)				*/
/****************************************************************/
void scene_disp_d( void )
{
	disp_mode_set() ;
#ifdef TARGET_DC
	cam_matrix_set( 0 ) ;
	list_disp( 7 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
#else
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
	cam_matrix_set( 0 ) ;
	list_disp( 7 ) ;
#endif
	scr_2d_matrix_set2() ;
	list_disp( 6 ) ;
}

/****************************************************************/
/*			Lists 4 and 5 with camera 0, and 3 with camera 1	*/
/****************************************************************/
void scene_disp_g( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 4 ) ;
	cam_matrix_set3( 0 ) ;
	list_disp( 5 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp( 3 ) ;
}

/****************************************************************/
/*			Lists 0 to 4 with cameras 0 to 3, and 5 in 2D		*/
/****************************************************************/
void scene_disp( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 0 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp( 1 ) ;
	cam_matrix_set3( 2 ) ;
	list_disp( 3 ) ;
	cam_matrix_set3( 3 ) ;
	list_disp( 4 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

/****************************************************************/
/*			Lists 0 and 1 with cameras 0 and 1, and 5 in 2D		*/
/****************************************************************/
void scene_disp_a( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 0 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp( 1 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

/****************************************************************/
/*			Lists 3 and 4 with cameras 0 and 1, and 5 in 2D		*/
/****************************************************************/
void scene_disp_b( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 3 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp( 4 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

#ifdef TARGET_DC
/****************************************************************/
/*			scene_disp_a with list 1 drawn by list_disp2		*/
/****************************************************************/
void scene_disp_j( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 0 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp2( 1 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

/****************************************************************/
/*			Lists 0 to 3 with cameras 0 to 2, list 1 by			*/
/*			list_disp2, and 5 in 2D								*/
/****************************************************************/
void scene_disp_k( void )
{
	disp_mode_set() ;
	cam_matrix_set3( 0 ) ;
	list_disp( 0 ) ;
	cam_matrix_set3( 1 ) ;
	list_disp2( 1 ) ;
	cam_matrix_set3( 2 ) ;
	list_disp( 3 ) ;
	scr_2d_matrix_set2() ;
	list_disp( 5 ) ;
}

#endif
/****************************************************************/
/*			Lists 5 and 3 with the fixed cameras 1 and 0		*/
/****************************************************************/
void scene_disp_h( void )
{
	disp_mode_set() ;
	scr_fix_matrix_set( 1 ) ;
	list_disp( 5 ) ;
	scr_fix_matrix_set( 0 ) ;
	list_disp( 3 ) ;
}

/*==============================================================*/
/*			The fight's models, list 7, and the flash as a		*/
/*			fighter's super combo starts						*/
/*==============================================================*/
static void game_obj_disp( void )
{
	int flash ;

	if( Sys->akebono_timer ) return ;
	flash = 0 ;
	if( Sys->akebono_type == 0 ){
		if( player_work[0].pl_special_req ){
			if( player_work[0].snk_groove ) return ;
			flash = 1 ;
		}
		if( player_work[1].pl_special_req ){
			if( player_work[1].snk_groove ) return ;
			flash = 1 ;
		}
	}
	cam_matrix_set( 0 ) ;
	list_disp( 7 ) ;
	if( flash ){
		if( !Sys->here_busy_flag ) flash_disp() ;
	}
}

/*==============================================================*/
/*			The fight's 2D lists, 6 in front and 5 behind		*/
/*==============================================================*/
static void game_front_disp( void )
{
	if( Sys->pit_off_flag ) return ;
	if( Sys->akebono_type == 4 && Sys->akebono_timer ) return ;
	scr_2d_matrix_set() ;
	list_disp( 6 ) ;
}

/*==============================================================*/
static void game_back_disp( void )
{
	if( Sys->pit_off_flag ) return ;
	if( Sys->akebono_type == 4 && Sys->akebono_timer ) return ;
	scr_2d_matrix_set() ;
	list_disp( 5 ) ;
}

/*==============================================================*/
/*			A list's works drawn: a sprite table, a box or a	*/
/*			model												*/
/*==============================================================*/
static void list_disp( Uint8 list )
{
	PLAYER_WORK *w ;

	w = Work_chain_top[list] ;
	if( !w ) return ;
	do {
		if( w->in_screen ){
			if( w->draw_type & OBJ_SPR_TBL ) spr_tbl_disp( w ) ;
			else if( w->draw_type & OBJ_BOX ) scr_box_disp( w ) ;
			else if( w->draw_type & OBJ_BOX_R ) scr_box_disp_r( w ) ;
			else if( w->obj ) obj_disp( w, list ) ;
		}
		w = w->work_next ;
	} while( w ) ;
}

#ifdef TARGET_DC
/*==============================================================*/
/*			The same, for the list scene_disp_j and				*/
/*			scene_disp_k draw this way							*/
/*==============================================================*/
static void list_disp2( Uint8 list )
{
	PLAYER_WORK *w ;

	w = Work_chain_top[list] ;
	if( !w ) return ;
	do {
		if( w->in_screen ){
			if( w->draw_type & OBJ_SPR_TBL ) spr_tbl_disp( w ) ;
			else if( w->draw_type & OBJ_BOX ) scr_box_disp( w ) ;
			else if( w->draw_type & OBJ_BOX_R ) scr_box_disp_r( w ) ;
			else if( w->obj ) obj_disp( w, list ) ;
		}
		w = w->work_next ;
	} while( w ) ;
}
#endif

/*==============================================================*/
/*			The sprites drawn by priority, the furthest first	*/
/*==============================================================*/
static void prio_disp( void )
{
	int i, j ;
	PLAYER_WORK *w ;

	Sys->sys_transnum = 0 ;
	prio_z[0] = 33.9375f ;
	prio_z[1] = 41.9375f ;
	prio_z[2] = 49.9375f ;
	prio_z[3] = 57.9375f ;
	prio_z[4] = 65.9375f ;
	prio_z[5] = 73.9375f ;
	prio_z[6] = 81.9375f ;
	prio_z[7] = 89.9375f ;
	cam_matrix_set2( 0 ) ;
	for( i = PRIO_MAX - 1 ; i >= 0 ; i -- ){
		for( j = 0 ; j < Trans_stk_ctr[i] ; j ++ ){
			w = Trans_stk_ptr[i][j] ;
			switch( w->chain_no ){
			case W_PL :
				pl_disp( w ) ;
				break ;
			case 3 :
			case 4 :
				spr_obj_disp( w ) ;
				break ;
			default :
				ef_disp( w ) ;
				break ;
			}
		}
	}
}

/*==============================================================*/
/*			The two fighters' names, at the top of the screen	*/
/*==============================================================*/
static void name_disp( void )
{
	MES_WORK mes ;
	PL_NAME name ;
#ifdef TARGET_DC
	char *str ;
#endif
	int len ;
	PLAYER_WORK *pl ;
#ifdef TARGET_DC
	Sint8 *code ;
#endif

	if( Sys->pit_off_flag ) return ;
	if( Sys->here_busy_flag ) return ;
	if( Sys->akebono_type == 4 && Sys->akebono_timer ) return ;
	obj_trnsl_mode( 4, 5 ) ;
	scr_2d_matrix_set() ;
#ifdef TARGET_DC
	pl = &player_work[0] ;
	if( pl->pl_color > 7 ) code = Sys->col_name[pl->pl_id] ;
	else code = pl_name_code[pl->pl_type] ;
	no2code( code, name.str ) ;
	str = name.str ;
	len = strlen( str ) ;
	mes.x = 32 ;
	mes.y = Sys->pit_y + 60 ;
	mes.type = 16 ;
	memcpy( mes.str, str, len ) ;
	mes.str[len] = 0 ;
	FontPut( &mes, 100.0f ) ;
	pl = &player_work[1] ;
	if( pl->pl_color > 7 ) code = Sys->col_name[pl->pl_id] ;
	else code = pl_name_code[pl->pl_type] ;
	len = no2code( code, name.str ) ;
	mes.x = ( 8 - len ) * 14 + 496 ;
	str = name.str ;
	len = strlen( str ) ;
	memcpy( mes.str, str, len ) ;
	mes.str[len] = 0 ;
	FontPut( &mes, 100.0f ) ;
#else
	pl = &player_work[0] ;
	if( Sys->country_flag == 0 ) strncpy( name.str, pl_name_jpn[pl->pl_type], 8 ) ;
	else strncpy( name.str, pl_name_etc[pl->pl_type], 8 ) ;
	name.str[8] = 0 ;
	len = strlen( name.str ) ;
	mes.x = 32 ;
	mes.y = Sys->pit_y + 60 ;
	mes.type = 16 ;
	memcpy( mes.str, name.str, len ) ;
	mes.str[len] = 0 ;
	FontPut( &mes, 100.0f ) ;
	pl = &player_work[1] ;
	if( Sys->country_flag == 0 ) strncpy( name.str, pl_name_jpn[pl->pl_type], 8 ) ;
	else strncpy( name.str, pl_name_etc[pl->pl_type], 8 ) ;
	name.str[8] = 0 ;
	len = strlen( name.str ) ;
	mes.x = ( 8 - len ) * 14 + 496 ;
#ifdef TARGET_US
	len = strlen( name.str ) ;
#endif
	memcpy( mes.str, name.str, len ) ;
	mes.str[len] = 0 ;
	FontPut( &mes, 100.0f ) ;
#endif
}

/****************************************************************/
/*			The screen covered in a colour, in 2D				*/
/****************************************************************/
void scene_disp_box( void )
{
	disp_mode_set() ;
	scr_2d_matrix_set2() ;
	box_disp( ScreenWork.color ) ;
}

/****************************************************************/
/*			List 9 in 2D										*/
/****************************************************************/
void scene_disp_i( void )
{
	disp_mode_set() ;
	scr_2d_matrix_set2() ;
	list_disp( 9 ) ;
}
