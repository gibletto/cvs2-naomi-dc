/* Ryu (fighter 00): the computer's play, its answers to what the opponent does (em_eye_ck). A
   part of EM00_DAT.BIN on the Dreamcast; PL_ADRS's bin_eme points here.

   em00_answer_tbl  a script for each answer, by its number (eye_reset)
   em00_answer_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                    (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                    CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em00_answer_tbl[];
extern const Uint16 em00_answer_00[], em00_answer_01[], em00_answer_02[], em00_answer_03[];

const Uint16 *const em00_answer_tbl[] = {
	em00_answer_00, em00_answer_01, em00_answer_02, em00_answer_03,
	em00_answer_00, em00_answer_00, em00_answer_00, em00_answer_00,
};

/* answer 0, answer 4, answer 5, answer 6, answer 7 */
const Uint16 em00_answer_00[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x4100 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0800 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4000 ),
				CMD_IF( IS_NEAR( 64 ) ),
					CMD_SPECIAL( 0x2810 ),
				CMD_ELSE,
					ATCK_REQ( 0x0500 ),
					CMD_SPECIAL( 0x4810 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_SUB( 4 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_CROUCH ),
				CMD_SPECIAL( 0x0800 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0820 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 1 */
const Uint16 em00_answer_01[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_IF( IS_EM_AIR ),
			CMD_SPECIAL( 0x0800 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_IF( IS_GAUGE( 48 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_IF( IS_EM_DOWN ),
							ONE_WAIT,
						CMD_ELSE,
							CMD_IF( IS_RANDOM ),
								CMD_SUPER( 0x5050 ),
							CMD_ELSE,
								CMD_SUPER( 0x5040 ),
							CMD_ENDIF,
						CMD_ENDIF,
					CMD_ELSE,
						CMD_ATCK( 0x4500 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_SPECIAL( 0x0800 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_EM_CROUCH ),
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x0800 ),
					CMD_ELSE,
						CMD_ATCK( 0x0500 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x0800 ),
					CMD_ELSE,
						CMD_SPECIAL( 0x0820 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	GO_TAIKI, CMD_FILL,
};

/* answer 2 */
const Uint16 em00_answer_02[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 96 ) ),
		WALK_DIST( 48 ),
		CMD_SUB( 15 ),
		ANSWER_WAIT,
		ATCK_REQ( 0x0100 ),
		ATCK_REQ( 0x0500 ),
		CMD_SPECIAL( 0x4890 ),
	CMD_ELSE,
		ONE_WAIT,
	CMD_ENDIF,
	GO_TAIKI,
};

/* answer 3 */
const Uint16 em00_answer_03[] = {
	RC_RESTART,
	ANSWER_WAIT,
	CMD_IF( IS_NEAR( 160 ) ),
		CMD_JUMP( 0x0000, 0x0100, 0 ),
	CMD_ENDIF,
	WALK_DIST( 48 ),
	GUARD_WAIT,
	ANSWER_WAIT,
	CMD_JUMP( 0x4200, 0x0102, 38 ),
	ANSWER_WAIT,
	CMD_IF( IS_GAUGE( 48 ) ),
		ATCK_REQ( 0x4100 ),
		CMD_SUPER( 0x5040 ),
	CMD_ENDIF,
	ANSWER_WAIT,
	CMD_IF( IS_TBL ),
		CMD_SUB( 27 ),
	CMD_ENDIF,
	GO_TAIKI,
};
