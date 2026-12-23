/* Dan (fighter 33): the computer's play, its second scripts, attacking. A part of EM21_DAT.BIN on
   the Dreamcast; PL_ADRS's bin_ema points here.

   em33_atck_tbl         a picker for each of its ranks of play (em_level; atck_reset)
   em33_atck_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em33_atck_pick_NN_sc  the picker's scripts, which its numbers pick
   em33_atck_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes
   em33_atck_unused_NN   scripts that nothing reaches */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em33_atck_tbl[];
extern const Uint8 em33_atck_pick_00[], em33_atck_pick_01[], em33_atck_pick_02[], em33_atck_pick_03[];
extern const Uint16 *const em33_atck_pick_00_sc[], *const em33_atck_pick_01_sc[],
	*const em33_atck_pick_02_sc[], *const em33_atck_pick_03_sc[];
extern const Uint16 em33_atck_unused_00[], em33_atck_00[], em33_atck_01[], em33_atck_02[], em33_atck_03[],
	em33_atck_04[], em33_atck_05[], em33_atck_06[], em33_atck_07[], em33_atck_08[];

const Uint8 *const em33_atck_tbl[] = {
	em33_atck_pick_00, em33_atck_pick_01, em33_atck_pick_02, em33_atck_pick_03,
};

/* rank 0 */
const Uint8 em33_atck_pick_00[] = {
	/* em_pick_top 0 */
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	/* em_pick_top 32 */
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	/* em_pick_top 64 */
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
};

const Uint16 *const em33_atck_pick_00_sc[] = {
	em33_atck_00, em33_atck_07, em33_atck_01,
};

const Uint16 em33_atck_unused_00[] = {	/* nothing reaches it */
	RC_RESTART,
	DASH_F,
	ANSWER_WAIT,
	DASH_B,
	ANSWER_WAIT,
	RUN_TIME( 180 ),
	ANSWER_WAIT,
	WALK_DIST( 160 ),
	ANSWER_WAIT,
	RUN_NEAR( 64 ),
	GO_TAIKI,
};

const Uint16 em33_atck_00[] = {
	RC_RESTART,
	WALK_NEAR( 96 ),
	COUNT_WAIT,
	CMD_JUMP( 0x4600, 0x0101, 72 ),
	COUNT_WAIT,
	CMD_ATCK( 0x4504 ),
	WALK_NEAR( 96 ),
	COUNT_WAIT,
	CMD_JUMP( 0x4600, 0x0101, 72 ),
	COUNT_WAIT,
	CMD_ATCK( 0x0404 ),
	COUNT_WAIT,
	CMD_ATCK( 0x4504 ),
	COUNT_WAIT,
	GO_TAIKI,
};

const Uint16 em33_atck_01[] = {
	RC_RESTART,
	CMD_SUB( 16 ),
	COUNT_WAIT,
	CMD_SUB( 1 ),
	COUNT_WAIT,
	CMD_SUB( 18 ),
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

/* rank 1 */
const Uint8 em33_atck_pick_01[] = {
	/* em_pick_top 0 */
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	/* em_pick_top 32 */
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	/* em_pick_top 64 */
	 0,  2,  0,  0,  0,  0,  0,  1,  0,  2,  0,  0,  0,  0,  0,  1,
	 0,  2,  0,  0,  0,  0,  0,  1,  0,  2,  0,  0,  0,  0,  0,  1,
};

const Uint16 *const em33_atck_pick_01_sc[] = {
	em33_atck_02, em33_atck_07, em33_atck_03,
};

const Uint16 em33_atck_02[] = {
	RC_RESTART,
	CMD_IF( IS_NEAR( 256 ) ),
		CMD_IF( IS_NEAR( 120 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x4600, 0x0001, 72 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x4810 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_SPECIAL( 0x0890 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_SPECIAL( 0x0880 ),
	CMD_ENDIF,
	WALK_NEAR( 96 ),
	COUNT_WAIT,
	CMD_IF( IS_NEAR( 96 ) ),
		CMD_ATCK( 0x4004 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2820 ),
		COUNT_WAIT,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em33_atck_03[] = {
	RC_RESTART,
	CMD_IF( IS_RANDOM ),
		CMD_SUB( 16 ),
	CMD_ELSE,
		CMD_SUB( 12 ),
	CMD_ENDIF,
	COUNT_WAIT,
	CMD_SUB( 1 ),
	COUNT_WAIT,
	CMD_SUB( 18 ),
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

/* rank 2 */
const Uint8 em33_atck_pick_02[] = {
	/* em_pick_top 0 */
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	/* em_pick_top 32 */
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	/* em_pick_top 64 */
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
};

const Uint16 *const em33_atck_pick_02_sc[] = {
	em33_atck_04, em33_atck_07, em33_atck_05,
};

const Uint16 em33_atck_04[] = {
	RC_RESTART,
	COUNT_WAIT,
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_ATCK( 0x4000 ),
	CMD_ENDIF,
	CMD_IF( IS_NEAR( 256 ) ),
		CMD_IF( IS_NEAR( 128 ) ),
			CMD_JUMP( 0x0200, 0x0002, 10 ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ELSE,
			COUNT_WAIT,
			CMD_ATCK( 0x0000 ),
			CMD_ATCK( 0x0400 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_SPECIAL( 0x2820 ),
	CMD_ENDIF,
	COUNT_WAIT,
	WALK_NEAR( 48 ),
	COUNT_WAIT,
	CMD_ATCK( 0x4000 ),
	COUNT_WAIT,
	WALK_NEAR( 48 ),
	GUARD_WAIT,
	COUNT_WAIT,
	CMD_IF( IS_NEAR( 64 ) ),
		CMD_ATCK( 0x4404 ),
	CMD_ELSE,
		CMD_IF( IS_EM_DOWN ),
			CMD_WAIT( 1 ),
		CMD_ELSE,
			CMD_SUPER( 0x5040 ),
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em33_atck_05[] = {
	RC_RESTART,
	CMD_IF( IS_RANDOM ),
		CMD_SUB( 16 ),
	CMD_ELSE,
		CMD_SUB( 12 ),
	CMD_ENDIF,
	COUNT_WAIT,
	CMD_SUB( 2 ),
	COUNT_WAIT,
	CMD_SUB( 18 ),
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

/* rank 3 */
const Uint8 em33_atck_pick_03[] = {
	/* em_pick_top 0 */
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	 2,  0,  0,  0,  0,  1,  1,  1,  2,  0,  0,  0,  0,  1,  1,  1,
	/* em_pick_top 32 */
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	 2,  0,  0,  0,  0,  0,  1,  1,  2,  0,  0,  0,  0,  0,  1,  1,
	/* em_pick_top 64 */
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
	 2,  0,  0,  0,  0,  0,  0,  1,  2,  0,  0,  0,  0,  0,  0,  1,
};

const Uint16 *const em33_atck_pick_03_sc[] = {
	em33_atck_06, em33_atck_07, em33_atck_08,
};

const Uint16 em33_atck_06[] = {
	RC_RESTART,
	COUNT_WAIT,
	SHOT_OUT_WAIT,
	COUNT_WAIT,
	CMD_SPECIAL( 0x0820 ),
	SHOT_OUT_WAIT,
	COUNT_WAIT,
	CMD_SPECIAL( 0x2810 ),
	SHOT_OUT_WAIT,
	COUNT_WAIT,
	CMD_SPECIAL( 0x2810 ),
	COUNT_WAIT,
	CMD_IF( IS_NEAR( 64 ) ),
		CMD_ATCK( 0x4008 ),
	CMD_ENDIF,
	CMD_IF( IS_NEAR( 256 ) ),
		CROUCH_WAIT,
		CMD_IF( IS_NEAR( 128 ) ),
			CMD_JUMP( 0x08a0, 0x0002, 20 ),
		CMD_ELSE,
			CMD_ATCK( 0x0000 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_SPECIAL( 0x2810 ),
	CMD_ENDIF,
	WALK_NEAR( 64 ),
	GUARD_WAIT,
	COUNT_WAIT,
	CMD_IF( IS_EM_DOWN ),
		CMD_WAIT( 1 ),
	CMD_ELSE,
		CMD_ATCK( 0x0000 ),
		CMD_SUPER( 0x5040 ),
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI,
};

const Uint16 em33_atck_07[] = {
	RC_RESTART,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 64 ),
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em33_atck_08[] = {
	RC_RESTART,
	CMD_IF( IS_RANDOM ),
		CMD_SUB( 16 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUB( 12 ),
		CMD_ELSE,
			CMD_SUB( 11 ),
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	CMD_SUB( 2 ),
	COUNT_WAIT,
	GO_TAIKI,
};
