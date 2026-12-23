/* Iori Yagami (fighter 17): the computer's play, its second scripts, attacking. A part of
   EM11_DAT.BIN on the Dreamcast; PL_ADRS's bin_ema points here.

   em17_atck_tbl         a picker for each of its ranks of play (em_level; atck_reset)
   em17_atck_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em17_atck_pick_NN_sc  the picker's scripts, which its numbers pick
   em17_atck_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em17_atck_tbl[];
extern const Uint8 em17_atck_pick_00[], em17_atck_pick_01[];
extern const Uint16 *const em17_atck_pick_00_sc[], *const em17_atck_pick_01_sc[];
extern const Uint16 em17_atck_00[], em17_atck_01[], em17_atck_02[], em17_atck_03[], em17_atck_04[],
	em17_atck_05[], em17_atck_06[], em17_atck_07[];

const Uint8 *const em17_atck_tbl[] = {
	em17_atck_pick_00, em17_atck_pick_00, em17_atck_pick_01, em17_atck_pick_01,
};

/* rank 0, rank 1 */
const Uint8 em17_atck_pick_00[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  6,  1,  1,  1,  1,  1,  1,  1,  7,
	 2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	/* em_pick_top 32 */
	 6,  0,  0,  0,  4,  4,  4,  4,  7,  1,  1,  1,  5,  5,  5,  5,
	 2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	/* em_pick_top 64 */
	 0,  0,  7,  4,  4,  4,  4,  4,  1,  1,  7,  5,  5,  5,  5,  5,
	 6,  6,  7,  6,  2,  2,  2,  2,  7,  7,  6,  7,  3,  3,  3,  3,
};

const Uint16 *const em17_atck_pick_00_sc[] = {
	em17_atck_00, em17_atck_01, em17_atck_02, em17_atck_03,
	em17_atck_04, em17_atck_05, em17_atck_06, em17_atck_07,
};

/* rank 2, rank 3 */
const Uint8 em17_atck_pick_01[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  6,  1,  1,  1,  1,  1,  1,  1,  7,
	 2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	/* em_pick_top 32 */
	 7,  0,  0,  6,  4,  4,  4,  4,  6,  1,  1,  7,  5,  5,  5,  5,
	 7,  2,  2,  2,  2,  2,  2,  2,  6,  3,  3,  3,  3,  3,  3,  3,
	/* em_pick_top 64 */
	 0,  0,  7,  4,  4,  4,  4,  4,  1,  1,  7,  5,  5,  5,  5,  5,
	 6,  6,  7,  6,  2,  2,  2,  2,  7,  7,  6,  7,  3,  3,  3,  3,
};

const Uint16 *const em17_atck_pick_01_sc[] = {
	em17_atck_00, em17_atck_01, em17_atck_02, em17_atck_03,
	em17_atck_04, em17_atck_05, em17_atck_06, em17_atck_07,
};

const Uint16 em17_atck_00[] = {
	RC_RESTART,
	WALK_FAR( 192 ),
	COUNT_WAIT,
	CMD_SPECIAL( 0x0810 ),
	CMD_JUMP( 0x0000, 0xff00, 0 ),
	COUNT_WAIT,
	CMD_SPECIAL( 0x0810 ),
	CMD_IF( IS_FAR( 192 ) ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em17_atck_01[] = {
	RC_RESTART,
	COUNT_WAIT,
	CMD_SPECIAL( 0x0800 ),
	CMD_SUB( 1 ),
	CMD_IF( IS_FAR( 224 ) ),
		CMD_IF( IS_LEVEL_LE( 28 ) ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	CMD_JUMP( 0x0000, 0xff00, 0 ),
	COUNT_WAIT,
	CMD_SPECIAL( 0x0800 ),
	CMD_SUB( 1 ),
	COUNT_WAIT,
	CMD_SUB( 2 ),
	GO_TAIKI,
};

const Uint16 em17_atck_02[] = {
	RC_RESTART,
	NEAR_WAIT( 128, 300 ),
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_IF( IS_LEVEL_GE( 20 ) ),
			CMD_IF( IS_EM_AIR ),
				CMD_IF( IS_EM_FALL ),
					CMD_SPECIAL( 0x2800 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_EM_ATCK ),
					CMD_SPECIAL( 0x2800 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_ATCK ),
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x2400 ),
				CMD_ELSE,
					CMD_SUB( 2 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI,
};

const Uint16 em17_atck_03[] = {
	RC_RESTART,
	NEAR_WAIT( 160, 300 ),
	CMD_IF( IS_NEAR( 160 ) ),
		CMD_IF( IS_LEVEL_GE( 24 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x2850 ),
			CMD_ELSE,
				CMD_IF( IS_EM_ATCK ),
					CMD_SPECIAL( 0x2800 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_ATCK ),
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x0842 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x0830 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		WALK_FAR( 192 ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI,
};

const Uint16 em17_atck_04[] = {
	RC_RESTART,
	CMD_IF( IS_NEAR( 216 ) ),
		CMD_IF( IS_NEAR( 112 ) ),
			CMD_IF( IS_EM_AIR ),
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x2400 ),
				CMD_ELSE,
					CMD_ATCK( 0x4000 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_NEAR( 104 ) ),
					CMD_ATCK( 0x2000 ),
				CMD_ELSE,
					CMD_ATCK( 0x2404 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			WALK_NEAR( 112 ),
			CMD_ATCK( 0x2404 ),
		CMD_ENDIF,
	CMD_ELSE,
		CROUCH_WAIT,
		CMD_WAIT( 60 ),
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0810 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2810 ),
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em17_atck_05[] = {
	RC_RESTART,
	CMD_IF( IS_NEAR( 192 ) ),
		CMD_IF( IS_NEAR( 112 ) ),
			CMD_IF( IS_EM_AIR ),
				CMD_JUMP( 0x0600, 0x0002, 1 ),
			CMD_ELSE,
				CMD_ATCK( 0x4400 ),
			CMD_ENDIF,
		CMD_ELSE,
			WALK_NEAR( 80 ),
			CMD_ATCK( 0x2400 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_WAIT( 60 ),
		CMD_IF( IS_NEAR( 128 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x2800 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0800 ),
			CMD_ENDIF,
			CMD_SUB( 1 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x4810 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em17_atck_06[] = {
	RC_RESTART,
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_JUMP( 0x4600, 0x0101, 48 ),
		CMD_ATCK( 0x0500 ),
		CMD_IF( IS_GAUGE( 96 ) ),
			CMD_SUPER( 0x5070 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4800 ),
		CMD_ENDIF,
	CMD_ELSE,
		WALK_NEAR( 128 ),
		CMD_IF( IS_GAUGE( 48 ) ),
			CMD_SUPER( 0x3070 ),
		CMD_ELSE,
			CMD_ATCK( 0x4500 ),
			CMD_SUB( 1 ),
			CMD_SPECIAL( 0x4800 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_RANDOM, CMD_FILL,
};

const Uint16 em17_atck_07[] = {
	RC_RESTART,
	COUNT_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_JUMP( 0x2600, 0x0102, 30 ),
		CMD_SUB( 2 ),
	CMD_ELSE,
		CMD_IF( IS_FAR( 160 ) ),
			CMD_IF( IS_RANDOM ),
				WALK_NEAR( 160 ),
				CMD_JUMP( 0x4200, 0x0102, 40 ),
				COUNT_WAIT,
				ATCK_REQ( 0x2100 ),
				CMD_SPECIAL( 0x0800 ),
				CMD_SUB( 1 ),
			CMD_ELSE,
				WALK_NEAR( 144 ),
				COUNT_WAIT,
				CMD_ATCK( 0x4000 ),
			CMD_ENDIF,
		CMD_ELSE,
			WALK_FAR( 160 ),
			CMD_JUMP( 0x4200, 0x0102, 38 ),
			COUNT_WAIT,
			CMD_IF( IS_EM_DOWN ),
				CMD_WAIT( 1 ),
			CMD_ELSE,
				CMD_IF( IS_LEVEL_GE( 20 ) ),
					ATCK_REQ( 0x2100 ),
					CMD_SUPER( 0x3070 ),
				CMD_ELSE,
					CMD_IF( IS_LEVEL_GE( 16 ) ),
						ATCK_REQ( 0x2100 ),
						CMD_SPECIAL( 0x0800 ),
						CMD_SUB( 1 ),
					CMD_ELSE,
						ATCK_REQ( 0x2100 ),
						CMD_SPECIAL( 0x0810 ),
						CMD_SUB( 1 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	COUNT_WAIT,
	GO_RANDOM,
};
