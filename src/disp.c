/* The frame's drawing: the fight's models, sprites by priority, names and 2D lists, and the other
   scenes' work lists, each with its camera. */
#include "system.h"
#include "nl.h"
#include "work.h"
#include "scr.h"
#include "pl_work.h"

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
