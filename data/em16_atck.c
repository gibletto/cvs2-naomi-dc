/* Kyo Kusanagi (fighter 16): the computer's play, its second scripts, attacking. A part of
   EM10_DAT.BIN on the Dreamcast; PL_ADRS's bin_ema points here.

   em16_atck_tbl         a picker for each of its ranks of play (em_level; atck_reset)
   em16_atck_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em16_atck_pick_NN_sc  the picker's scripts, which its numbers pick
   em16_atck_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em16_atck_tbl[];
extern const Uint8 em16_atck_pick_00[];
extern const Uint16 *const em16_atck_pick_00_sc[];
extern const Uint16 em16_atck_00[], em16_atck_01[], em16_atck_02[], em16_atck_03[], em16_atck_04[],
	em16_atck_05[], em16_atck_06[], em16_atck_07[];

const Uint8 *const em16_atck_tbl[] = {
	em16_atck_pick_00, em16_atck_pick_00, em16_atck_pick_00, em16_atck_pick_00,
};

/* rank 0, rank 1, rank 2, rank 3 */
const Uint8 em16_atck_pick_00[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  0,  2,  2,  2,  2,  1,  1,  1,  1,
	 3,  3,  3,  3,  4,  4,  4,  4,  5,  5,  5,  5,  5,  5,  5,  5,
	/* em_pick_top 64 */
	 6,  6,  6,  6,  0,  0,  0,  0,  2,  2,  2,  2,  1,  1,  1,  1,
	 3,  3,  3,  3,  4,  4,  4,  4,  7,  7,  7,  7,  5,  5,  5,  5,
};

const Uint16 *const em16_atck_pick_00_sc[] = {
	em16_atck_00, em16_atck_01, em16_atck_02, em16_atck_03,
	em16_atck_04, em16_atck_05, em16_atck_06, em16_atck_07,
};

const Uint16 em16_atck_00[] = {
	RC_RESTART,
	CMD_SUB( 0 ),
	COUNT_WAIT,
	CMD_SUB( 7 ),
	COUNT_WAIT,
	CMD_SUB( 10 ),
	COUNT_WAIT,
	CMD_SUB( 9 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em16_atck_01[] = {
	RC_RESTART,
	COUNT_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_JUMP( 0x2600, 0x0101, 80 ),
	CMD_ELSE,
		CMD_IF( IS_NEAR( 112 ) ),
			CMD_ATCK( 0x4400 ),
		CMD_ELSE,
			CMD_ATCK( 0x4100 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em16_atck_02[] = {
	RC_RESTART,
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			WALK_NEAR( 72 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x2500 ),
		CMD_ELSE,
			WALK_NEAR( 64 ),
			CMD_ATCK( 0x0100 ),
			CMD_ATCK( 0x4100 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			WALK_NEAR( 80 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x2500 ),
		CMD_ELSE,
			WALK_NEAR( 56 ),
			CMD_ATCK( 0x0100 ),
			CMD_ATCK( 0x4100 ),
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_RANDOM_4 ),
		CMD_SUB( 3 ),
	CMD_ENDIF,
	CMD_SUB( 10 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em16_atck_03[] = {
	RC_RESTART,
	CMD_SUB( 9 ),
	CMD_SUB( 3 ),
	CMD_IF( IS_FAR( 168 ) ),
		WALK_NEAR( 168 ),
	CMD_ENDIF,
	CMD_JUMP( 0x2600, 0x0102, 32 ),
	CMD_ATCK( 0x2500 ),
	CMD_JUMP( 0x2600, 0x0102, 32 ),
	CMD_ATCK( 0x0400 ),
	CMD_ATCK( 0x2400 ),
	CMD_JUMP( 0x2600, 0x0102, 32 ),
	CMD_ATCK( 0x4500 ),
	WALK_NEAR( 72 ),
	CMD_SUB( 10 ),
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x28b0 ),
		COUNT_WAIT,
		SHOT_OUT_WAIT,
		CMD_SPECIAL( 0x48b0 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x0830 ),
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em16_atck_04[] = {
	RC_RESTART,
	CMD_SUB( 2 ),
	COUNT_WAIT,
	CMD_SUB( 5 ),
	COUNT_WAIT,
	WALK_F_TIME( 30 ),
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x48b0 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x0830 ),
	CMD_ENDIF,
	CMD_SUB( 1 ),
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em16_atck_05[] = {
	RC_RESTART,
	CMD_SUB( 6 ),
	COUNT_WAIT,
	WALK_NEAR( 96 ),
	CMD_SUB( 2 ),
	COUNT_WAIT,
	CMD_SUB( 4 ),
	CMD_IF( IS_RANDOM ),
		CMD_SUB( 10 ),
	CMD_ENDIF,
	CMD_IF( IS_HIT_37 ),
		CMD_SUB( 3 ),
	CMD_ENDIF,
	COUNT_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em16_atck_06[] = {
	RC_RESTART,
	CMD_IF( IS_FAR( 136 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x08b0 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2820 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_FAR( 80 ) ),
			CMD_IF( IS_EM_AIR ),
				CMD_ATCK( 0x4400 ),
				COUNT_WAIT,
				CMD_SPECIAL( 0x08b0 ),
			CMD_ELSE,
				CMD_IF( IS_EM_CROUCH ),
					CMD_IF( IS_RANDOM ),
						CMD_ATCK( 0x2500 ),
						CMD_SPECIAL( 0x08b0 ),
					CMD_ELSE,
						CMD_ATCK( 0x2500 ),
						CMD_SPECIAL( 0x0830 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x2880 ),
					CMD_ELSE,
						CMD_SPECIAL( 0x2820 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_LEVEL_GE( 20 ) ),
				CMD_SPECIAL( 0x2810 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0810 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_SUB( 9 ),
	GO_TAIKI,
};

const Uint16 em16_atck_07[] = {
	RC_RESTART,
	CMD_SUB( 9 ),
	CMD_SUB( 0 ),
	COUNT_WAIT,
	CMD_SUB( 1 ),
	CMD_SUB( 6 ),
	COUNT_WAIT,
	WALK_NEAR( 80 ),
	CMD_IF( IS_EM_AIR ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ENDIF,
	CMD_SUB( 9 ),
	COUNT_WAIT,
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x28b0 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2830 ),
	CMD_ENDIF,
	CMD_IF( IS_RANDOM ),
		CMD_SUB( 10 ),
	CMD_ENDIF,
	GO_TAIKI,
};
