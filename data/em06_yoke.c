/* E. Honda (fighter 06): the computer's play, its third scripts, dodging. A part of EM06_DAT.BIN on
   the Dreamcast; PL_ADRS's bin_emy points here.

   em06_yoke_tbl         a picker for each of the opponent's frames, by its frame_act's yoke_no
                         (yoke_reset)
   em06_yoke_pick_NN     a picker (CPU_PICK): three rows of 32 numbers, a row for each em_pick_top
                         (0, 32 or 64, by the difficulty and the round), of which one is taken at
                         random
   em06_yoke_pick_NN_sc  the picker's scripts, which its numbers pick
   em06_yoke_NN          a script, in cpu_cmd.h's commands: first what it does when the fighter gets
                         up (RC_), last the command that says what runs next (GO_, or SUB_RETURN),
                         then CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint8 *const em06_yoke_tbl[];
extern const Uint8 em06_yoke_pick_00[], em06_yoke_pick_01[];
extern const Uint16 *const em06_yoke_pick_00_sc[], *const em06_yoke_pick_01_sc[];
extern const Uint16 em06_yoke_00[], em06_yoke_01[], em06_yoke_02[], em06_yoke_03[], em06_yoke_04[],
	em06_yoke_05[], em06_yoke_06[], em06_yoke_07[];

const Uint8 *const em06_yoke_tbl[] = {
	em06_yoke_pick_00, em06_yoke_pick_01, em06_yoke_pick_00,
};

/* yoke_no 0, yoke_no 2 */
const Uint8 em06_yoke_pick_00[] = {
	/* em_pick_top 0 */
	 0,  1,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	 4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  7,  7,
	/* em_pick_top 32 */
	 0,  1,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	 4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  7,  7,
	/* em_pick_top 64 */
	 2,  2,  2,  2,  3,  3,  3,  3,  4,  4,  4,  4,  5,  5,  5,  5,
	 4,  5,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  7,  7,
};

const Uint16 *const em06_yoke_pick_00_sc[] = {
	em06_yoke_00, em06_yoke_01, em06_yoke_02, em06_yoke_03,
	em06_yoke_04, em06_yoke_05, em06_yoke_06, em06_yoke_07,
};

/* yoke_no 1 */
const Uint8 em06_yoke_pick_01[] = {
	/* em_pick_top 0 */
	 0,  1,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	 4,  4,  4,  4,  4,  4,  4,  4,  4,  4,  5,  5,  6,  6,  7,  7,
	/* em_pick_top 32 */
	 0,  1,  2,  2,  2,  2,  2,  2,  3,  3,  3,  3,  3,  3,  3,  3,
	 4,  4,  4,  4,  5,  5,  5,  5,  6,  6,  6,  6,  6,  6,  7,  7,
	/* em_pick_top 64 */
	 3,  4,  4,  4,  4,  4,  4,  4,  5,  5,  5,  5,  5,  5,  5,  5,
	 6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  6,  7,  7,
};

const Uint16 *const em06_yoke_pick_01_sc[] = {
	em06_yoke_00, em06_yoke_01, em06_yoke_02, em06_yoke_03,
	em06_yoke_04, em06_yoke_05, em06_yoke_06, em06_yoke_07,
};

const Uint16 em06_yoke_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM ),
		CMD_JUMP( 0x4600, 0xff01, 48 ),
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em06_yoke_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_GUARD,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 104 ) ),
		CMD_ATCK( 0x4500 ),
	CMD_ELSE,
		CMD_JUMP( 0x4200, 0x0102, 30 ),
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em06_yoke_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 64 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_ATCK( 0x4400 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x0600, 0x0002, 10 ),
			CMD_ELSE,
				CMD_ATCK( 0x4500 ),
				CMD_SPECIAL( 0x4800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 64 ) ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x4500 ),
		CMD_ELSE,
			CMD_IF( IS_EM_SHOT ),
				ANSWER_STOP,
				EM_SHOT_WAIT( 80 ),
				ANSWER_START,
				CMD_JUMP( 0x4600, 0x0101, 40 ),
			CMD_ELSE,
				CMD_IF( IS_NEAR( 112 ) ),
					CMD_ATCK( 0x4100 ),
					CMD_SPECIAL( 0x4830 ),
				CMD_ELSE,
					CMD_ATCK( 0x4500 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em06_yoke_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 80 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2400 ),
			CMD_ELSE,
				CMD_ATCK( 0x4100 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_FAR( 144 ) ),
				CMD_GUARD,
				ONE_WAIT,
			CMD_ELSE,
				CMD_JUMP( 0x4600, 0x0002, 8 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 32 ) ),
			CMD_ATCK( 0x4008 ),
		CMD_ELSE,
			CMD_IF( IS_NEAR( 48 ) ),
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_IF( IS_EM_SHOT ),
					ANSWER_STOP,
					EM_SHOT_WAIT( 96 ),
					ANSWER_START,
					CMD_IF( IS_RANDOM_4 ),
						CMD_GUARD,
					CMD_ELSE,
						CMD_SPECIAL( 0x4810 ),
					CMD_ENDIF,
					ONE_WAIT,
				CMD_ELSE,
					CMD_ATCK( 0x0100 ),
					CMD_SPECIAL( 0x0830 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

const Uint16 em06_yoke_04[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_NEAR( 80 ) ),
			CMD_ATCK( 0x4000 ),
			CMD_SPECIAL( 0x4830 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM_4 ),
				CMD_ATCK( 0x4400 ),
			CMD_ELSE,
				CMD_JUMP( 0x4600, 0xff02, 8 ),
				CMD_SPECIAL( 0x4800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_SHOT ),
			ANSWER_STOP,
			EM_SHOT_WAIT( 96 ),
			ANSWER_START,
			CMD_IF( IS_RANDOM_4 ),
				CMD_SPECIAL( 0x4810 ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_IF( IS_RANDOM_4 ),
					CMD_GUARD,
					ONE_WAIT,
				CMD_ELSE,
					CMD_JUMP( 0x4600, 0x0101, 48 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_NEAR( 64 ) ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_GUARD,
				ONE_WAIT,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	ONE_WAIT,
	GO_TAIKI,
};

const Uint16 em06_yoke_05[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		JUMP_CATCH( 0x0001, 0x0101, 40 ),
	CMD_ELSE,
		CMD_IF( IS_EM_SHOT ),
			ANSWER_STOP,
			EM_SHOT_WAIT( 80 ),
			ANSWER_START,
			CMD_IF( IS_RANDOM_4 ),
				CMD_JUMP( 0x4200, 0x0001, 48 ),
			CMD_ELSE,
				CMD_JUMP( 0x4600, 0x0101, 48 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_NEAR( 56 ) ),
				CMD_IF( IS_RANDOM_4 ),
					CMD_GUARD_1,
				CMD_ELSE,
					CMD_SPECIAL( 0x4850 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_ATCK( 0x4000 ),
				CMD_IF( IS_HIT ),
					CMD_SPECIAL( 0x4830 ),
				CMD_ELSE,
					ANSWER_STOP,
					CROUCH_WAIT,
					CMD_WAIT( 60 ),
					ANSWER_START,
					CMD_SPECIAL( 0x4800 ),
					CMD_ATCK( 0x4000 ),
					CMD_SPECIAL( 0x4830 ),
					CMD_JUMP( 0x4600, 0x0102, 8 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

const Uint16 em06_yoke_06[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_GAUGE( 48 ) ),
		ANSWER_STOP,
		CROUCH_WAIT,
		CMD_WAIT( 60 ),
		ANSWER_START,
		CMD_IF( IS_EM_AIR ),
			CMD_IF( IS_RANDOM_4 ),
				CMD_GUARD,
				ONE_WAIT,
			CMD_ELSE,
				CMD_JUMP( 0x4200, 0x0101, 48 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_SHOT ),
				CMD_GUARD,
				CMD_SUPER( 0x1040 ),
			CMD_ELSE,
				CMD_IF( IS_NEAR( 144 ) ),
					CMD_SUPER( 0x5040 ),
					CMD_SPECIAL( 0x0800 ),
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x0810 ),
						CMD_SPECIAL( 0x4800 ),
					CMD_ELSE,
						CMD_SPECIAL( 0x4810 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_AIR ),
			JUMP_CATCH( 0x0001, 0x0101, 40 ),
		CMD_ELSE,
			CMD_IF( IS_EM_SHOT ),
				ANSWER_STOP,
				EM_SHOT_WAIT( 88 ),
				ANSWER_START,
				JUMP_CATCH( 0x0001, 0x0101, 40 ),
			CMD_ELSE,
				CMD_ATCK( 0x4100 ),
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x0800 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x2810 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	ONE_WAIT,
	GO_TAIKI,
};

const Uint16 em06_yoke_07[] = {
	RC_RESTART,
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_ROLL,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};
