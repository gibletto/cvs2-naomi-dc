/* God Rugal (a boss) (fighter 46): the computer's play, its answers to what the opponent does
   (em_eye_ck). A part of EM2E_DAT.BIN on the Dreamcast; PL_ADRS's bin_eme points here.

   em46_answer_tbl  a script for each answer, by its number (eye_reset)
   em46_answer_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                    (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                    CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em46_answer_tbl[];
extern const Uint16 em46_answer_00[], em46_answer_01[], em46_answer_02[], em46_answer_03[];

const Uint16 *const em46_answer_tbl[] = {
	em46_answer_00, em46_answer_01, em46_answer_02, em46_answer_03,
};

/* answer 0 */
const Uint16 em46_answer_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_RANDOM ),
			CMD_SUB( 13 ),
		CMD_ELSE,
			CMD_SUB( 10 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_IF( IS_NEAR( 64 ) ),
					ATCK_REQ( 0x0400 ),
					CMD_SUB( 10 ),
				CMD_ELSE,
					CMD_SUB( 6 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_GAUGE( 144 ) ),
					CMD_IF( IS_EM_DOWN ),
						ONE_WAIT,
					CMD_ELSE,
						CMD_IF( IS_RANDOM ),
							CMD_SUB( 19 ),
						CMD_ELSE,
							CMD_SUB( 18 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ELSE,
					CMD_SUB( 7 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_CROUCH ),
				CMD_SUB( 10 ),
			CMD_ELSE,
				CMD_SUB( 21 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 1 */
const Uint16 em46_answer_01[] = {
	RC_RESTART,
	CMD_IF( IS_CHANCE( 20 ) ),
		CMD_IF( IS_EM_ATCK ),
			CMD_SUB( 0 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM_4 ),
			CMD_ROLL,
		CMD_ELSE,
			CMD_IF( IS_NEAR( 80 ) ),
				CMD_IF( IS_GAUGE( 96 ) ),
					CMD_SUB( 11 ),
				CMD_ELSE,
					CMD_SUB( 10 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SUB( 0 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

/* answer 2 */
const Uint16 em46_answer_02[] = {
	RC_RESTART,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 64 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUB( 16 ),
		CMD_ELSE,
			CMD_SUB( 17 ),
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

/* answer 3 */
const Uint16 em46_answer_03[] = {
	RC_RESTART,
	CMD_IF( IS_GROOVE( 4 ) ),
		CMD_MAX( 0x0000 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x08a0 ),
	CMD_ENDIF,
	WALK_DIST( 96 ),
	CMD_IF( IS_EM_DOWN ),
		ATCK_REQ( 0x4500 ),
		CMD_SUB( 10 ),
	CMD_ELSE,
		CMD_IF( IS_GAUGE( 144 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_SUB( 19 ),
			CMD_ELSE,
				CMD_SUB( 18 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_GAUGE( 48 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SUB( 11 ),
				CMD_ELSE,
					CMD_SUB( 15 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SUB( 10 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 128 ),
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};
