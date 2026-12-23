/* Rolento (fighter 47): the computer's play, its third scripts, dodging. A part of EM2F_DAT.BIN on
   the Dreamcast; PL_ADRS's bin_emy points here.

   em47_yoke_tbl         a picker for each of the opponent's frames, by its frame_act's yoke_no
                         (yoke_reset)
   em47_yoke_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em47_yoke_pick_NN_sc  the picker's scripts, which its numbers pick
   em47_yoke_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em47_yoke_tbl[];
extern const Uint8 em47_yoke_pick_00[], em47_yoke_pick_01[], em47_yoke_pick_02[];
extern const Uint16 *const em47_yoke_pick_00_sc[], *const em47_yoke_pick_01_sc[],
	*const em47_yoke_pick_02_sc[];
extern const Uint16 em47_yoke_00[], em47_yoke_01[], em47_yoke_02[], em47_yoke_03[], em47_yoke_04[],
	em47_yoke_05[], em47_yoke_06[], em47_yoke_07[], em47_yoke_08[], em47_yoke_09[], em47_yoke_10[],
	em47_yoke_11[], em47_yoke_12[], em47_yoke_13[], em47_yoke_14[], em47_yoke_15[], em47_yoke_16[],
	em47_yoke_17[];

const Uint8 *const em47_yoke_tbl[] = {
	em47_yoke_pick_00, em47_yoke_pick_01, em47_yoke_pick_02,
};

/* yoke_no 0 */
const Uint8 em47_yoke_pick_00[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 2,  2,  2,  2,  2,  2,  2,  2,  5,  5,  5,  5,  6,  6,  6,  6,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  5,  1,  1,  1,  1,  1,  1,  1,  5,
	 2,  2,  2,  2,  2,  2,  2,  6,  3,  3,  3,  3,  3,  3,  3,  6,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  5,  4,  4,  1,  1,  1,  1,  1,  5,  4,  4,
	 2,  2,  2,  2,  2,  6,  4,  4,  3,  3,  3,  3,  3,  6,  4,  4,
};

const Uint16 *const em47_yoke_pick_00_sc[] = {
	em47_yoke_00, em47_yoke_01, em47_yoke_02, em47_yoke_03,
	em47_yoke_03, em47_yoke_04, em47_yoke_05,
};

/* yoke_no 1 */
const Uint8 em47_yoke_pick_01[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  4,  4,  1,  1,  1,  1,  1,  1,  4,  4,
	 2,  2,  2,  2,  2,  2,  4,  4,  3,  3,  3,  3,  3,  3,  6,  6,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  4,  4,  1,  1,  1,  1,  1,  1,  4,  4,
	 2,  2,  2,  5,  5,  5,  4,  4,  3,  3,  3,  3,  3,  3,  6,  6,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  0,  4,  4,  1,  1,  1,  1,  1,  1,  4,  4,
	 2,  2,  2,  5,  5,  5,  4,  4,  3,  3,  3,  6,  6,  6,  6,  6,
};

const Uint16 *const em47_yoke_pick_01_sc[] = {
	em47_yoke_06, em47_yoke_07, em47_yoke_08, em47_yoke_09,
	em47_yoke_10, em47_yoke_11, em47_yoke_12,
};

/* yoke_no 2 */
const Uint8 em47_yoke_pick_02[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  4,  4,  1,  1,  1,  1,  1,  1,  4,  4,
	 2,  2,  2,  2,  2,  2,  4,  4,  3,  3,  3,  3,  3,  3,  4,  4,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  4,  1,  1,  1,  1,  1,  1,  1,  4,
	 2,  2,  2,  2,  2,  2,  2,  4,  3,  3,  3,  3,  3,  3,  3,  4,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  0,  4,  4,  1,  1,  1,  1,  1,  1,  4,  4,
	 2,  2,  2,  2,  2,  2,  4,  4,  3,  3,  3,  3,  3,  3,  4,  4,
};

const Uint16 *const em47_yoke_pick_02_sc[] = {
	em47_yoke_13, em47_yoke_14, em47_yoke_15, em47_yoke_16,
	em47_yoke_17,
};

const Uint16 em47_yoke_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 3 ),
	CMD_SUB( 6 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ONE_WAIT,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			CMD_IF( IS_NEAR( 144 ) ),
				CMD_ATCK( 0x2000 ),
			CMD_ELSE,
				ONE_WAIT,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_NEAR( 144 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SUB( 4 ),
					ANSWER_WAIT,
					CMD_ATCK( 0x4000 ),
				CMD_ELSE,
					CMD_SUB( 6 ),
				CMD_ENDIF,
			CMD_ELSE,
				ONE_WAIT,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em47_yoke_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_EM_ATCK ),
			CMD_GUARD,
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			CMD_JUMP( 0x4200, 0xff01, 128 ),
		CMD_ELSE,
			CMD_IF( IS_EM_CROUCH ),
				CMD_IF( IS_RANDOM ),
					CMD_SUB( 5 ),
				CMD_ELSE,
					CMD_ATCK( 0x2404 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SUB( 4 ),
				CMD_JUMP_1( 0x2200, 0x0101, 144 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_EM_JUMP_B ),
			CMD_IF( IS_NEAR( 48 ) ),
				CMD_SUB( 3 ),
			CMD_ELSE,
				CMD_IF( IS_FAR( 256 ) ),
					CMD_SUB( 12 ),
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_JUMP_1( 0x0200, 0x0101, 128 ),
					CMD_ELSE,
						CMD_SUB( 12 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_JUMP_V ),
				CMD_IF( IS_NEAR( 48 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_ATCK( 0x2000 ),
					CMD_ELSE,
						CMD_ATCK( 0x4000 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_FAR( 256 ) ),
						CMD_SUB( 12 ),
					CMD_ELSE,
						CMD_JUMP_1( 0x2600, 0x0101, 128 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_NEAR( 112 ) ),
					CMD_ATCK( 0x2000 ),
				CMD_ELSE,
					CMD_IF( IS_NEAR( 192 ) ),
						CMD_IF( IS_RANDOM ),
							CMD_ATCK( 0x2400 ),
						CMD_ELSE,
							CMD_SUB( 6 ),
						CMD_ENDIF,
					CMD_ELSE,
						CMD_IF( IS_RANDOM ),
							CMD_SUB( 12 ),
						CMD_ELSE,
							CMD_SUB( 6 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 160 ) ),
			CMD_IF( IS_NEAR( 136 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x0100 ),
				CMD_ELSE,
					CMD_ATCK( 0x2100 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x4004 ),
				CMD_ELSE,
					CMD_ATCK( 0x4100 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SUB( 5 ),
			CMD_ELSE,
				CMD_SUB( 4 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_04[] = {
	RC_RESTART,
	ANSWER_WAIT,
	EM_ATCK_COPY,
	ANSWER_WAIT,
	CMD_ATCK( 0x4500 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_05[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_JUMP( 0x2600, 0x0101, 128 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_06[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 6 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_07[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		CMD_IF( IS_NONE_25 ),
			CMD_GUARD,
			ONE_WAIT,
		CMD_ELSE,
			CMD_IF( IS_EM_ATCK ),
				CMD_GUARD,
				ONE_WAIT,
			CMD_ELSE,
				CMD_JUMP( 0x0000, 0x0100, 0 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em47_yoke_08[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 11 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_09[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_SHOT ),
		CMD_IF( IS_NONE_25 ),
			CMD_GUARD,
			ONE_WAIT,
		CMD_ELSE,
			CMD_IF( IS_EM_ATCK ),
				CMD_GUARD,
				ONE_WAIT,
			CMD_ELSE,
				CMD_SUB( 6 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em47_yoke_10[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ONE_WAIT,
	CMD_ELSE,
		CMD_SUB( 8 ),
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_11[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 12 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_12[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_JUMP_1( 0x2200, 0x0101, 128 ),
	ANSWER_WAIT,
	CMD_IF( IS_LEVEL_GE( 20 ) ),
		CMD_SUB( 7 ),
	CMD_ELSE,
		CMD_ATCK( 0x4000 ),
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_13[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ONE_WAIT,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em47_yoke_14[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 4 ),
	CMD_SUB( 10 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_15[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		CMD_IF( IS_GAUGE( 48 ) ),
			CMD_SUB( 16 ),
		CMD_ELSE,
			CMD_ATCK( 0x4400 ),
		CMD_ENDIF,
	CMD_ELSE,
		ANSWER_STOP,
		GUARD_WAIT,
		ANSWER_START,
		CMD_SUB( 7 ),
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em47_yoke_16[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_SUB( 4 ),
	CMD_SUB( 9 ),
	GO_TAIKI, CMD_FILL,
};

const Uint16 em47_yoke_17[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_ATCK ),
		CMD_GUARD,
		ANSWER_STOP,
		GUARD_WAIT,
		ANSWER_START,
		CMD_ATCK( 0x2408 ),
	CMD_ELSE,
		CMD_IF( IS_EM_RISE ),
			ONE_WAIT,
		CMD_ENDIF,
		ANSWER_STOP,
		GUARD_WAIT,
		ANSWER_START,
		CMD_IF( IS_NEAR( 96 ) ),
			CMD_ATCK( 0x2408 ),
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};
