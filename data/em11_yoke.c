/* Sakura (fighter 11): the computer's play, its third scripts, dodging. A part of EM0B_DAT.BIN on
   the Dreamcast; PL_ADRS's bin_emy points here.

   em11_yoke_tbl         a picker for each of the opponent's frames, by its frame_act's yoke_no
                         (yoke_reset)
   em11_yoke_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em11_yoke_pick_NN_sc  the picker's scripts, which its numbers pick
   em11_yoke_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em11_yoke_tbl[];
extern const Uint8 em11_yoke_pick_00[], em11_yoke_pick_01[], em11_yoke_pick_02[];
extern const Uint16 *const em11_yoke_pick_00_sc[], *const em11_yoke_pick_01_sc[],
	*const em11_yoke_pick_02_sc[];
extern const Uint16 em11_yoke_00[], em11_yoke_01[], em11_yoke_02[], em11_yoke_03[], em11_yoke_04[],
	em11_yoke_05[], em11_yoke_06[], em11_yoke_07[], em11_yoke_08[];

const Uint8 *const em11_yoke_tbl[] = {
	em11_yoke_pick_00, em11_yoke_pick_01, em11_yoke_pick_02,
};

/* yoke_no 0 */
const Uint8 em11_yoke_pick_00[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 1,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 1,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,
};

const Uint16 *const em11_yoke_pick_00_sc[] = {
	em11_yoke_00, em11_yoke_01, em11_yoke_02,
};

/* yoke_no 1 */
const Uint8 em11_yoke_pick_01[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
};

const Uint16 *const em11_yoke_pick_01_sc[] = {
	em11_yoke_03, em11_yoke_04,
};

/* yoke_no 2 */
const Uint8 em11_yoke_pick_02[] = {
	/* em_pick_top 0 */
	 0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 1,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,
	/* em_pick_top 32 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 1,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,
	/* em_pick_top 64 */
	 0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,
	 2,  2,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
};

const Uint16 *const em11_yoke_pick_02_sc[] = {
	em11_yoke_05, em11_yoke_06, em11_yoke_07, em11_yoke_08,
};

const Uint16 em11_yoke_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_RANDOM_4 ),
			CMD_JUMP( 0x2600, 0x0001, 80 ),
		CMD_ELSE,
			CMD_IF( IS_NEAR( 96 ) ),
				CMD_IF( IS_EM_JUMP_F ),
					CMD_ATCK( 0x4100 ),
				CMD_ELSE,
					CMD_IF( IS_EM_JUMP_V ),
						CMD_JUMP( 0x2200, 0x0101, 176 ),
					CMD_ELSE,
						CMD_IF( IS_RANDOM ),
							CMD_SPECIAL( 0x0810 ),
							CMD_SUB( 1 ),
						CMD_ELSE,
							CMD_SPECIAL( 0x0800 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_JUMP( 0x0600, 0x0101, 176 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x4810 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_ATCK ),
			EM_ATCK_WAIT( 10 ),
		CMD_ELSE,
			CMD_ATCK( 0x4400 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0101, 128 ),
		CMD_ELSE,
			CMD_IF( IS_NEAR( 96 ) ),
				CMD_IF( IS_NEAR( 48 ) ),
					CMD_ATCK( 0x4000 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x4810 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_JUMP( 0x0200, 0x0101, 176 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x4800 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_ATCK ),
			CMD_IF( IS_NEAR( 96 ) ),
				CMD_ATCK( 0x4500 ),
				CMD_SUB( 1 ),
			CMD_ELSE,
				CMD_GUARD_1,
				ONE_WAIT,
			CMD_ENDIF,
		CMD_ELSE,
			ATCK_REQ( 0x4000 ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 96 ) ),
			WALK_DIST( 80 ),
			CROUCH_WAIT,
			ANSWER_STOP,
			EM_HIGH_WAIT( 80 ),
			ANSWER_START,
			ATCK_REQ( 0x4100 ),
			CMD_SPECIAL( 0x0800 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4820 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_ATCK ),
			CMD_IF( IS_NEAR( 112 ) ),
				CMD_IF( IS_GAUGE( 48 ) ),
					CMD_SUPER( 0x5070 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x0810 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SPECIAL( 0x4820 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_JUMP( 0x2600, 0x0101, 144 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em11_yoke_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 192 ) ),
		CMD_SPECIAL( 0x4820 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0800 ),
		CMD_ELSE,
			CMD_JUMP( 0x4200, 0x0101, 160 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_04[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_GAUGE( 48 ) ),
		CMD_IF( IS_NEAR( 96 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4500 ),
				CMD_SUB( 1 ),
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 18 ) ),
					CMD_ATCK( 0x4400 ),
				CMD_ELSE,
					CMD_SUPER( 0x5060 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x4600, 0x0102, 20 ),
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 18 ) ),
					CMD_SPECIAL( 0x0800 ),
				CMD_ELSE,
					CMD_SUPER( 0x5050 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x2600, 0x0102, 18 ),
		CMD_ELSE,
			CMD_JUMP( 0x2600, 0x0102, 18 ),
			CMD_IF( IS_GAUGE( 48 ) ),
				CMD_SUPER( 0x5050 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0820 ),
				CMD_SPECIAL( 0x0800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_05[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_NEAR( 64 ) ),
		CMD_SPECIAL( 0x0810 ),
		CMD_SUB( 1 ),
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			ANSWER_STOP,
			EM_HIGH_WAIT( 128 ),
			ANSWER_START,
			CMD_SPECIAL( 0x4800 ),
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_06[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_NEAR( 64 ) ),
		ANSWER_STOP,
		EM_HIGH_WAIT( 64 ),
		ANSWER_START,
		CMD_ATCK( 0x4400 ),
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			WALK_NEAR( 128 ),
			ANSWER_STOP,
			EM_HIGH_WAIT( 96 ),
			ANSWER_START,
			CMD_ATCK( 0x2400 ),
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em11_yoke_07[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_NEAR( 64 ) ),
		ANSWER_STOP,
		EM_HIGH_WAIT( 4 ),
		ANSWER_START,
		CMD_SPECIAL( 0x2820 ),
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			ANSWER_STOP,
			EM_HIGH_WAIT( 96 ),
			ANSWER_START,
			CMD_IF( IS_NEAR( 32 ) ),
				EM_AIR_WAIT,
				ATCK_REQ( 0x2000 ),
			CMD_ENDIF,
			CMD_SPECIAL( 0x4810 ),
			CMD_SUB( 1 ),
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em11_yoke_08[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	CMD_IF( IS_NEAR( 64 ) ),
		ANSWER_STOP,
		EM_HIGH_WAIT( 4 ),
		ANSWER_START,
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x2500 ),
			CMD_SPECIAL( 0x0810 ),
			CMD_SUB( 1 ),
		CMD_ELSE,
			ATCK_REQ( 0x4000 ),
			CMD_SPECIAL( 0x4810 ),
			CMD_SUB( 1 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			ANSWER_STOP,
			EM_HIGH_WAIT( 96 ),
			ANSWER_START,
			CMD_IF( IS_NEAR( 32 ) ),
				EM_AIR_WAIT,
				ATCK_REQ( 0x2000 ),
			CMD_ENDIF,
			CMD_IF( IS_GAUGE( 48 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SUPER( 0x5050 ),
				CMD_ELSE,
					CMD_SUPER( 0x5060 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SPECIAL( 0x4800 ),
			CMD_ENDIF,
		CMD_ELSE,
			ONE_WAIT,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};
