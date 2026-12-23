/* Balrog (the boxer) (fighter 32): the computer's play, its third scripts, dodging. A part of
   EM20_DAT.BIN on the Dreamcast; PL_ADRS's bin_emy points here.

   em32_yoke_tbl         a picker for each of the opponent's frames, by its frame_act's yoke_no
                         (yoke_reset)
   em32_yoke_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em32_yoke_pick_NN_sc  the picker's scripts, which its numbers pick
   em32_yoke_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em32_yoke_tbl[];
extern const Uint8 em32_yoke_pick_00[], em32_yoke_pick_01[], em32_yoke_pick_02[];
extern const Uint16 *const em32_yoke_pick_00_sc[], *const em32_yoke_pick_01_sc[],
	*const em32_yoke_pick_02_sc[];
extern const Uint16 em32_yoke_00[], em32_yoke_01[], em32_yoke_02[], em32_yoke_03[], em32_yoke_04[],
	em32_yoke_05[], em32_yoke_06[], em32_yoke_07[], em32_yoke_08[], em32_yoke_09[], em32_yoke_10[],
	em32_yoke_11[], em32_yoke_12[], em32_yoke_13[];

const Uint8 *const em32_yoke_tbl[] = {
	em32_yoke_pick_00, em32_yoke_pick_01, em32_yoke_pick_02,
};

/* yoke_no 0 */
const Uint8 em32_yoke_pick_00[] = {
	/* em_pick_top 0 */
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
	/* em_pick_top 32 */
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
	/* em_pick_top 64 */
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
	 0,  1,  2,  3,  4,  5,  6,  7,  0,  1,  2,  3,  4,  5,  6,  7,
};

const Uint16 *const em32_yoke_pick_00_sc[] = {
	em32_yoke_00, em32_yoke_01, em32_yoke_02, em32_yoke_03,
	em32_yoke_04, em32_yoke_05, em32_yoke_06, em32_yoke_07,
};

const Uint16 em32_yoke_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 80 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2000 ),
			CMD_ELSE,
				CMD_ATCK( 0x4100 ),
			CMD_ENDIF,
		CMD_ELSE,
			ANSWER_STOP,
			EM_HIGH_WAIT( 72 ),
			CMD_ATCK( 0x4000 ),
			ANSWER_START,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 136 ) ),
			CMD_ATCK( 0x4000 ),
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 104 ) ),
		CMD_IF( IS_EM_AIR ),
			ONE_WAIT,
		CMD_ELSE,
			CMD_IF( IS_EM_CROUCH ),
				CMD_JUMP( 0x4600, 0x0102, 28 ),
				ANSWER_WAIT,
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x4500 ),
					CMD_SUB( 1 ),
				CMD_ELSE,
					WALK_NEAR( 48 ),
					GUARD_WAIT,
					ANSWER_WAIT,
					CMD_SUB( 0 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_ATCK( 0x4500 ),
				CMD_SUB( 1 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_JUMP( 0x0200, 0x0101, 128 ),
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 144 ) ),
		CMD_IF( IS_NEAR( 64 ) ),
			CMD_JUMP( 0x0200, 0xff02, 1 ),
		CMD_ELSE,
			CMD_JUMP( 0x0200, 0x0001, 96 ),
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em32_yoke_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_IF( IS_EM_AIR ),
			ANSWER_STOP,
			CROUCH_WAIT,
			EM_HIGH_WAIT( 48 ),
			CMD_SPECIAL( 0x0840 ),
			ANSWER_START,
		CMD_ELSE,
			CMD_SPECIAL( 0x4840 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			CMD_SPECIAL( 0x2810 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2800 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_04[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_NEAR( 96 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0840 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0800 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4800 ),
		CMD_ELSE,
			CMD_ATCK( 0x4000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_05[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 160 ) ),
			CMD_SPECIAL( 0x0800 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2850 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x4000 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x2800 ),
			CMD_ELSE,
				CMD_ATCK( 0x4400 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_06[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_CROUCH ),
		CMD_IF( IS_NEAR( 176 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x4200, 0x0102, 28 ),
				ANSWER_WAIT,
				ATCK_REQ( 0x0100 ),
				CMD_SPECIAL( 0x0800 ),
			CMD_ELSE,
				CMD_JUMP( 0x0200, 0x0101, 80 ),
				ANSWER_WAIT,
				ANSWER_STOP,
				WALK_NEAR( 48 ),
				GUARD_WAIT,
				CMD_SUB( 0 ),
				ANSWER_START,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_SPECIAL( 0x4820 ),
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em32_yoke_07[] = {
	RC_RESTART,
	ANSWER_WAIT,
	ANSWER_STOP,
	CROUCH_WAIT,
	ANSWER_START,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 64 ) ),
			CMD_SPECIAL( 0x0840 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x4800 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x4810 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

/* yoke_no 1 */
const Uint8 em32_yoke_pick_01[] = {
	/* em_pick_top 0 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	/* em_pick_top 32 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	/* em_pick_top 64 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
};

const Uint16 *const em32_yoke_pick_01_sc[] = {
	em32_yoke_08, em32_yoke_09, em32_yoke_10, em32_yoke_11,
};

const Uint16 em32_yoke_08[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		CMD_GUARD,
		ONE_WAIT,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 208 ) ),
			CMD_JUMP( 0x4600, 0x0102, 28 ),
			ANSWER_WAIT,
			CMD_ATCK( 0x4500 ),
			CMD_SUB( 1 ),
		CMD_ELSE,
			CMD_GUARD,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_09[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		ANSWER_STOP,
		EM_SHOT_WAIT( 64 ),
		CMD_SPECIAL( 0x2850 ),
		ANSWER_START,
	CMD_ELSE,
		ANSWER_STOP,
		CMD_WAIT( 14 ),
		EM_SHOT_WAIT( 64 ),
		CMD_SPECIAL( 0x0850 ),
		ANSWER_START,
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI,
};

const Uint16 em32_yoke_10[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		ANSWER_STOP,
		EM_SHOT_WAIT( 72 ),
		CMD_ROLL,
		ANSWER_START,
	CMD_ELSE,
		ANSWER_STOP,
		CMD_WAIT( 14 ),
		EM_SHOT_WAIT( 72 ),
		CMD_JUMP( 0x0200, 0x0001, 80 ),
		ANSWER_START,
	CMD_ENDIF,
	CMD_IF( IS_EM_AIR ),
		CMD_SPECIAL( 0x2810 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2820 ),
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_11[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		ANSWER_STOP,
		EM_SHOT_WAIT( 72 ),
		CMD_JUMP( 0x0200, 0x0001, 80 ),
		ANSWER_START,
	CMD_ELSE,
		ANSWER_STOP,
		CMD_WAIT( 14 ),
		EM_SHOT_WAIT( 72 ),
		CMD_JUMP( 0x0200, 0x0001, 80 ),
		ANSWER_START,
	CMD_ENDIF,
	CMD_IF( IS_EM_AIR ),
		CMD_SPECIAL( 0x2810 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2820 ),
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI,
};

/* yoke_no 2 */
const Uint8 em32_yoke_pick_02[] = {
	/* em_pick_top 0 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	/* em_pick_top 32 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	/* em_pick_top 64 */
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
	 0,  0,  1,  1,  2,  2,  3,  3,  0,  0,  1,  1,  2,  2,  3,  3,
};

const Uint16 *const em32_yoke_pick_02_sc[] = {
	em32_yoke_12, em32_yoke_12, em32_yoke_13, em32_yoke_13,
};

const Uint16 em32_yoke_12[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ANSWER_STOP,
		WALK_NEAR( 48 ),
		GUARD_WAIT,
		CMD_SUB( 0 ),
		ANSWER_START,
	CMD_ELSE,
		ANSWER_STOP,
		EM_HIGH_WAIT( 96 ),
		ANSWER_START,
		CMD_SPECIAL( 0x4820 ),
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em32_yoke_13[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ANSWER_STOP,
		CROUCH_WAIT,
		EM_HIGH_WAIT( 96 ),
		ANSWER_START,
		CMD_IF( IS_NEAR( 192 ) ),
			CMD_SPECIAL( 0x2800 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4800 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			CMD_IF( IS_EM_RISE ),
				ANSWER_STOP,
				CROUCH_WAIT,
				CMD_WAIT( 16 ),
				ANSWER_START,
			CMD_ENDIF,
			ANSWER_STOP,
			EM_HIGH_WAIT( 96 ),
			CMD_SPECIAL( 0x4810 ),
			ANSWER_START,
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};
