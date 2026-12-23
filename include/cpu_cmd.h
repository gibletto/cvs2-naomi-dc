/* The computer's scripts (data/emNN_*.c) as words: each command is a word, its group in the high byte
   and its number in the low one, then the words it reads. cpu.c has the routine for each command,
   and tools/chardata.py takes every command's form from this file.

   A script starts with a word saying what it does when the fighter gets up (RC_), then its
   commands; it ends in one of the GO_ commands, then a fill to the next four bytes. A command
   from CMD_IF opens a block that CMD_ENDIF closes, with a CMD_ELSE between: where the condition
   fails the commands up to the else or the end are passed over. A distance is in dots between the
   fighters, a time in frames. */
#ifndef CPU_CMD_H
#define CPU_CMD_H

/* a script's first word: as it gets up (enemy_reset) */
#define RC_GO_ON		0	/* its script goes on */
#define RC_RESTART		1	/* starts again */
#define RC_RANDOM		2	/* either, by chance */

/* the fill to the next four bytes, after a script's last command (the assembler's) */
#define CMD_FILL		0x0009

/* group 0: the waits */
#define CMD_WAIT( time )	0x0000, ( time )	/* a wait of the frames read */
#define CROUCH_WAIT		0x0001	/* crouching down, unless it already crouches */
#define STAND_WAIT		0x0002	/* standing up, unless it already stands */
#define EM_AIR_WAIT		0x0003	/* while the opponent is in the air */
#define EM_HIGH_WAIT( y )	0x0004, ( y )	/* while the opponent is higher than y */
#define EM_ATCK_COPY		0x0005	/* the opponent's coming attack, copied */
#define EM_ATCK_WAIT( time )	0x0006, ( time )	/* while the opponent attacks */
#define EM_SHOT_WAIT( dist )	0x0007, ( dist )	/* while the opponent's shot is farther than dist */
#define ANSWER_WAIT		0x0008	/* the count, in an answer or a script picked */
#define SHOT_OUT_WAIT		0x0009	/* while its own shot is out */
#define GUARD_WAIT		0x000a	/* while it guards */
#define COUNT_WAIT		0x000b	/* the count set by the script */
#define ONE_WAIT		0x000c	/* a frame */
#define TIME_WAIT( time )	0x000d, ( time )
#define NEAR_WAIT( dist, time )	0x000e, ( dist ), ( time )	/* until the opponent is nearer than dist */
#define FAR_WAIT( dist, time )	0x000f, ( dist ), ( time )	/* until it is farther */
#define EM_FREE_WAIT		0x0010	/* until the opponent is free */
#define DIST_ATCK		0x0011	/* an attack by the opponent's distance and height */
#define FREE_WAIT		0x0012	/* until its attack's step lets it go */

/* group 1: walks, runs and rolls */
#define WALK_NEAR( dist )	0x0100, ( dist )	/* walking in to dist */
#define WALK_FAR( dist )	0x0101, ( dist )	/* walking back to dist */
#define WALK_DIST( dist )	0x0102, ( dist )	/* either, to dist */
#define WALK_F_TIME( time )	0x0103, ( time )	/* walking forward for a time */
#define WALK_B_TIME( time )	0x0104, ( time )	/* walking back */
#define WALK_NEAR_TIME( dist, time )	0x0105, ( dist ), ( time )
#define WALK_FAR_TIME( dist, time )	0x0106, ( dist ), ( time )
#define WALK_DIST_TIME( dist, time )	0x0107, ( dist ), ( time )
#define CMD_ROLL		0x0108	/* a roll, in the grooves that roll */
#define DASH_F			0x0109	/* a dash forward, in the grooves that step */
#define DASH_B			0x010a	/* a dash back */
#define RUN_TIME( time )	0x010b, ( time )	/* a run for a time, in the grooves that run */
#define RUN_NEAR( dist )	0x010c, ( dist )	/* a run in to dist */

/* group 2: jumps, with an attack (as ATCK's), how (the way in the high byte, the kind in the low)
   and a time for the kind that waits */
#define CMD_JUMP( atck, how, time )	0x0200, ( atck ), ( how ), ( time )
#define CMD_JUMP_1( atck, how, time )	0x0201, ( atck ), ( how ), ( time )	/* the same */
#define JUMP_SKIP( atck, how, time )	0x0202, ( atck ), ( how ), ( time )	/* none: its words passed over */
#define JUMP_CATCH( atck, how, time )	0x0203, ( atck ), ( how ), ( time )	/* with a throw in the air */

/* group 3: attacks: the button in the low four bits, and a kind and a strength above (em_atck_read) */
#define CMD_ATCK( atck )	0x0300, ( atck )
#define ATCK_REQ( atck )	0x0301, ( atck )	/* the same, with the request left for cpu_req_ck */
#define CMD_CHARGE( time )	0x0302, ( time )	/* the gauge charged, in the groove that charges */
#define CMD_MAX( none )		0x0303, ( none )	/* the max mode, in the groove that has it */

/* group 4: a special move, if the character can */
#define CMD_SPECIAL( atck )	0x0400, ( atck )

/* group 5 */
#define CMD_SUPER( atck )	0x0500, ( atck )	/* a super combo, if the character can */
#define CMD_CC( atck )		0x0501, ( atck )	/* a custom combo, in the groove that has them */

/* group 6: a block, on one of the conditions below */
#define CMD_IF( cond )		0x0600, cond
#define CMD_ELSE		0x0601
#define CMD_ENDIF		0x0602

/* group 7: the second set of scripts started from this one */
#define SCRIPT_1		0x0700	/* this script kept as its first */
#define SCRIPT_1_RANDOM		0x0701	/* the same, by the chances in a table */

/* group 8: a guard, while the opponent attacks (the low byte is not read) */
#define CMD_GUARD		0x0800
#define CMD_GUARD_1		0x0801

/* group 9: the answers it may give (bits of em_eye_flag), above a level of play */
#define ANSWER_ON( level, bits )	0x0900, ( level ), ( bits )
#define ANSWER_OFF( level, bits )	0x0901, ( level ), ( bits )
#define ANSWER_START		0x0902
#define ANSWER_STOP		0x0903

/* group 11: a throw, or the attack if it does not take: the button in the high byte, the kind in the low */
#define CMD_THROW( atck )	0x0b00, ( atck )

/* group 12: a script of the sub part (data/emNN_sub.c) by its number, and the return from one */
#define CMD_SUB( no )		0x0c00, ( no )
#define SUB_RETURN		0x0c01

/* the end of a script: to the second set, back to the first, or either by chance */
#define GO_ATCK			0xff00
#define GO_TAIKI		0xff01
#define GO_RANDOM		0xff02

/* the conditions of CMD_IF, by their number (em_read60_tbl), then the words each reads */
#define IS_NEAR( dist )		0, ( dist )	/* the opponent no farther than dist */
#define IS_FAR( dist )		1, ( dist )
#define IS_RANDOM		2	/* one time in two */
#define IS_GAUGE( n )		3, ( n )	/* its gauge at n */
#define IS_EM_AIR		4	/* the opponent in the air */
#define IS_EM_CROUCH		5	/* the opponent crouching */
#define IS_EM_DOWN		6	/* the opponent down, or thrown */
#define IS_EM_SHOT		7	/* the opponent's shot out */
#define IS_EM_SHOT_FAR( dist )	8, ( dist )
#define IS_EM_SHOT_NEAR( dist )	9, ( dist )
#define IS_EM_ATCK		10	/* the opponent attacking */
#define IS_EM_JUMP_F		11	/* the opponent's jump forward */
#define IS_EM_JUMP_V		12	/* straight up */
#define IS_EM_JUMP_B		13	/* back */
#define IS_EM_ATCK_OUT		14
#define IS_LEVEL_LE( level )	15, ( level )	/* the level of play */
#define IS_LEVEL_GE( level )	16, ( level )
#define IS_SHOT			17	/* its own shot out */
#define IS_EM_LIFE( life )	18, ( life )	/* the opponent's vitality below life */
#define IS_EM_LIFE_LOW		19	/* below its own */
#define IS_EM_RISE		20	/* the opponent rising in a jump */
#define IS_EM_FALL		21	/* falling */
#define IS_EM_LOW( y )		22, ( y )
#define IS_EM_HIGH( y )		23, ( y )
#define IS_NONE_24		24
#define IS_NONE_25		25
#define IS_LIFE( life )		26, ( life )	/* its own vitality */
#define IS_RANDOM_4		27	/* one time in four */
#define IS_EM_CHAR( no )	28, ( no )	/* the opponent the character no */
#define IS_CHAR( no )		29, ( no )
#define IS_HIT			30	/* its attack has hit */
#define IS_HIT_37		37	/* the same */
#define IS_ORIG_COMBO		38	/* in an original combo (oricom_flag) */
#define IS_NONE_39		39
#define IS_GROOVE( no )		40, ( no )	/* its groove */
#define IS_CHANCE( n )		41, ( n )	/* n + 1 times in 32 */
#define IS_MAX			42	/* its gauge at its max */
#define IS_TBL			43	/* by the chances in a table */

#endif
