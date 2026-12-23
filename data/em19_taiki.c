/* Ryo Sakazaki (fighter 19): the computer's play, its first scripts, what it does standing by. A
   part of EM13_DAT.BIN on the Dreamcast; PL_ADRS's bin_emt points here.

   em19_taiki_tbl  a script for each of its ranks of play (em_level; taiki_reset)
   em19_taiki_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                   (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                   CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em19_taiki_tbl[];
extern const Uint16 em19_taiki_00[], em19_taiki_01[], em19_taiki_02[], em19_taiki_03[];

const Uint16 *const em19_taiki_tbl[] = {
	em19_taiki_00, em19_taiki_01, em19_taiki_02, em19_taiki_03,
};

/* rank 0 */
const Uint16 em19_taiki_00[] = {
	RC_GO_ON,
	ANSWER_ON( 20, 0xffff ),
	ANSWER_WAIT,
	WALK_DIST( 192 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 224 ),
	SCRIPT_1_RANDOM,
	WALK_DIST( 128 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 256 ),
	CROUCH_WAIT,
	ANSWER_WAIT,
	CMD_WAIT( 60 ),
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	GO_ATCK, CMD_FILL,
};

/* rank 1 */
const Uint16 em19_taiki_01[] = {
	RC_GO_ON,
	ANSWER_ON( 18, 0xffff ),
	ANSWER_WAIT,
	WALK_DIST( 224 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	WALK_DIST( 160 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 128 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 32 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	GO_ATCK,
};

/* rank 2 */
const Uint16 em19_taiki_02[] = {
	RC_GO_ON,
	ANSWER_ON( 16, 0xffff ),
	ANSWER_WAIT,
	WALK_DIST( 256 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 80 ),
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 160 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 64 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	CMD_IF( IS_FAR( 160 ) ),
		CMD_SUB( 3 ),
	CMD_ENDIF,
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	GO_ATCK,
};

/* rank 3 */
const Uint16 em19_taiki_03[] = {
	RC_GO_ON,
	ANSWER_ON( 14, 0xffff ),
	ANSWER_WAIT,
	WALK_DIST( 128 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 272 ),
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	WALK_DIST( 64 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	WALK_DIST( 160 ),
	SCRIPT_1_RANDOM,
	ANSWER_WAIT,
	CMD_IF( IS_FAR( 160 ) ),
		CMD_SUB( 3 ),
	CMD_ENDIF,
	SCRIPT_1_RANDOM,
	CMD_IF( IS_TBL ),
		CMD_SUB( 4 ),
	CMD_ENDIF,
	GO_ATCK,
};
