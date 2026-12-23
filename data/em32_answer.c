/* Balrog (the boxer) (fighter 32): the computer's play, its answers to what the opponent does
   (em_eye_ck). A part of EM20_DAT.BIN on the Dreamcast; PL_ADRS's bin_eme points here.

   em32_answer_tbl  a script for each answer, by its number (eye_reset)
   em32_answer_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                    (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                    CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em32_answer_tbl[];
extern const Uint16 em32_answer_00[], em32_answer_01[], em32_answer_02[], em32_answer_03[];

const Uint16 *const em32_answer_tbl[] = {
	em32_answer_00, em32_answer_01, em32_answer_02, em32_answer_03,
	em32_answer_00, em32_answer_00, em32_answer_00, em32_answer_00,
};

/* answer 0, answer 4, answer 5, answer 6, answer 7 */
const Uint16 em32_answer_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM ),
		GUARD_WAIT,
		CMD_SUB( 0 ),
	CMD_ELSE,
		CMD_ATCK( 0x4500 ),
		CMD_SUB( 1 ),
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 1 */
const Uint16 em32_answer_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_IF( IS_EM_AIR ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0810 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_CROUCH ),
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x4500 ),
					CMD_SUB( 1 ),
				CMD_ELSE,
					CMD_ATCK( 0x4500 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x4000 ),
				CMD_ELSE,
					CMD_ATCK( 0x4500 ),
					CMD_SUB( 1 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

/* answer 2 */
const Uint16 em32_answer_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 160 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0810 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0850 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_SPECIAL( 0x4810 ),
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 3 */
const Uint16 em32_answer_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_GAUGE( 48 ) ),
		ANSWER_STOP,
		WALK_DIST( 160 ),
		CMD_JUMP( 0x4200, 0x0102, 28 ),
		ATCK_REQ( 0x4100 ),
		CMD_SUPER( 0x5080 ),
		ANSWER_START,
	CMD_ELSE,
		CMD_IF( IS_NEAR( 160 ) ),
			WALK_NEAR( 48 ),
			GUARD_WAIT,
			CMD_SUB( 0 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4800 ),
		CMD_ENDIF,
	CMD_ENDIF,
	ANSWER_WAIT,
	GO_TAIKI, CMD_FILL,
};
