/* Chun Li (fighter 02): the computer's play, its answers to what the opponent does (em_eye_ck).
   A part of EM02_DAT.BIN on the Dreamcast; PL_ADRS's bin_eme points here.

   em02_answer_tbl  a script for each answer, by its number (eye_reset)
   em02_answer_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                    (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                    CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em02_answer_tbl[];
extern const Uint16 em02_answer_00[], em02_answer_01[], em02_answer_02[], em02_answer_03[];

const Uint16 *const em02_answer_tbl[] = {
	em02_answer_00, em02_answer_01, em02_answer_02, em02_answer_03,
	em02_answer_00, em02_answer_00, em02_answer_00, em02_answer_00,
};

/* answer 0, answer 4, answer 5, answer 6, answer 7 */
const Uint16 em02_answer_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_SUB( 4 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0002, 16 ),
			CMD_ATCK( 0x2500 ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4506 ),
			CMD_ELSE,
				CMD_ATCK( 0x2404 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_CROUCH ),
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x0800 ),
				CMD_ATCK( 0x4500 ),
			CMD_ELSE,
				CMD_ATCK( 0x4506 ),
			CMD_ENDIF,
		CMD_ELSE,
			GUARD_WAIT,
			CMD_ATCK( 0x2100 ),
			CMD_ATCK( 0x4100 ),
			CMD_SPECIAL( 0x4820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 1 */
const Uint16 em02_answer_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 80 ) ),
		CMD_IF( IS_EM_AIR ),
			CMD_IF( IS_EM_HIGH( 48 ) ),
				CROUCH_WAIT,
				EM_HIGH_WAIT( 48 ),
			CMD_ENDIF,
			CMD_SPECIAL( 0x4800 ),
			CMD_SUB( 10 ),
		CMD_ELSE,
			CMD_IF( IS_GAUGE( 144 ) ),
				CMD_SUPER( 0x5030 ),
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 24 ) ),
					SHOT_OUT_WAIT,
					CMD_SPECIAL( 0x4820 ),
				CMD_ELSE,
					CMD_ATCK( 0x0400 ),
					CMD_SPECIAL( 0x0841 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		WALK_DIST( 96 ),
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x2500 ),
		CMD_ELSE,
			CMD_ATCK( 0x4506 ),
		CMD_ENDIF,
		CMD_ATCK( 0x4500 ),
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 2 */
const Uint16 em02_answer_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 96 ) ),
		CMD_JUMP( 0x4600, 0x0102, 1 ),
		CMD_SPECIAL( 0x4800 ),
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

/* answer 3 */
const Uint16 em02_answer_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_FAR( 128 ) ),
		CMD_JUMP( 0x0000, 0x0100, 0 ),
	CMD_ENDIF,
	CMD_IF( IS_GAUGE( 144 ) ),
		CMD_IF( IS_EM_LIFE( 48 ) ),
			CMD_IF( IS_NEAR( 64 ) ),
				WALK_FAR( 64 ),
			CMD_ENDIF,
			CROUCH_WAIT,
			GUARD_WAIT,
			CMD_SPECIAL( 0x0810 ),
		CMD_ELSE,
			CROUCH_WAIT,
			GUARD_WAIT,
			CMD_WAIT( 16 ),
		CMD_ENDIF,
		CMD_SUPER( 0x1030 ),
		CMD_IF( IS_EM_DOWN ),
			CMD_SUPER( 0x3050 ),
			CMD_SUB( 10 ),
		CMD_ENDIF,
	CMD_ELSE,
		WALK_DIST( 160 ),
		CMD_JUMP( 0x4200, 0x0101, 48 ),
		ATCK_REQ( 0x0000 ),
		ATCK_REQ( 0x0000 ),
		CMD_ATCK( 0x0400 ),
		CMD_ATCK( 0x2400 ),
		CMD_SPECIAL( 0x4842 ),
	CMD_ENDIF,
	CMD_IF( IS_TBL ),
		CMD_SUB( 11 ),
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};
