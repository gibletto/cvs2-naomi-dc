/* Vega (the claw) (fighter 08): the computer's play, the scripts CMD_SUB runs and SUB_RETURN
   leaves. A part of EM08_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em08_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em08_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em08_sub_tbl[];
extern const Uint16 em08_sub_00[], em08_sub_01[], em08_sub_02[], em08_sub_03[], em08_sub_04[], em08_sub_05[],
	em08_sub_06[], em08_sub_07[], em08_sub_08[], em08_sub_09[], em08_sub_10[], em08_sub_11[], em08_sub_12[],
	em08_sub_13[], em08_sub_14[];

const Uint16 *const em08_sub_tbl[] = {
	em08_sub_00, em08_sub_01, em08_sub_02, em08_sub_03,
	em08_sub_04, em08_sub_05, em08_sub_06, em08_sub_07,
	em08_sub_08, em08_sub_09, em08_sub_10, em08_sub_11,
	em08_sub_12, em08_sub_13, em08_sub_14,
};

/* CMD_SUB( 0 ) */
const Uint16 em08_sub_00[] = {
	CMD_IF( IS_LEVEL_LE( 4 ) ),
		CMD_IF( IS_CHANCE( 2 ) ),
			CMD_GUARD,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_LEVEL_LE( 8 ) ),
			CMD_IF( IS_CHANCE( 4 ) ),
				CMD_GUARD,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_LEVEL_LE( 12 ) ),
				CMD_IF( IS_CHANCE( 6 ) ),
					CMD_GUARD,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 16 ) ),
					CMD_IF( IS_RANDOM_4 ),
						CMD_GUARD,
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_LEVEL_LE( 20 ) ),
						CMD_IF( IS_CHANCE( 12 ) ),
							CMD_GUARD,
						CMD_ENDIF,
					CMD_ELSE,
						CMD_IF( IS_LEVEL_LE( 24 ) ),
							CMD_IF( IS_RANDOM ),
								CMD_GUARD,
							CMD_ENDIF,
						CMD_ELSE,
							CMD_IF( IS_LEVEL_LE( 28 ) ),
								CMD_IF( IS_CHANCE( 20 ) ),
									CMD_GUARD,
								CMD_ENDIF,
							CMD_ELSE,
								CMD_IF( IS_CHANCE( 24 ) ),
									CMD_GUARD,
								CMD_ENDIF,
							CMD_ENDIF,
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	ONE_WAIT,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 1 ) */
const Uint16 em08_sub_01[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_ATCK( 0x2404 ),
	CMD_ENDIF,
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x0000 ),
		CMD_ELSE,
			CMD_ATCK( 0x0400 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x0100 ),
		CMD_ELSE,
			CMD_ATCK( 0x0500 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 2 ) */
const Uint16 em08_sub_02[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x4000 ),
		CMD_ELSE,
			CMD_ATCK( 0x4404 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x4100 ),
		CMD_ELSE,
			CMD_ATCK( 0x4500 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ) */
const Uint16 em08_sub_03[] = {
	CMD_IF( IS_CHANCE( 26 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0102, 26 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 26 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0102, 8 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 8 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 4 ) */
const Uint16 em08_sub_04[] = {
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_IF( IS_EM_ATCK_OUT ),
			CMD_IF( IS_RANDOM ),
				CMD_THROW( 0x0000 ),
			CMD_ELSE,
				CMD_THROW( 0x0100 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 5 ) */
const Uint16 em08_sub_05[] = {
	CMD_IF( IS_RANDOM ),
		CMD_ATCK( 0x0500 ),
		CMD_ATCK( 0x0500 ),
	CMD_ELSE,
		CMD_ATCK( 0x0100 ),
		CMD_ATCK( 0x0100 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 6 ) */
const Uint16 em08_sub_06[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_LEVEL_LE( 20 ) ),
			CMD_SUPER( 0x1050 ),
		CMD_ELSE,
			CMD_IF( IS_LEVEL_LE( 28 ) ),
				CMD_SUPER( 0x3050 ),
			CMD_ELSE,
				CMD_SUPER( 0x5050 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_LEVEL_LE( 20 ) ),
			CMD_SUPER( 0x1080 ),
		CMD_ELSE,
			CMD_IF( IS_LEVEL_LE( 28 ) ),
				CMD_SUPER( 0x3080 ),
			CMD_ELSE,
				CMD_SUPER( 0x5080 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em08_sub_07[] = {
	CMD_IF( IS_LEVEL_LE( 20 ) ),
		CMD_SUPER( 0x1060 ),
	CMD_ELSE,
		CMD_IF( IS_LEVEL_LE( 28 ) ),
			CMD_SUPER( 0x3060 ),
		CMD_ELSE,
			CMD_SUPER( 0x5060 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em08_sub_08[] = {
	CROUCH_WAIT,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM_4 ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2810 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em08_sub_09[] = {
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 64 ),
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ELSE,
			CMD_ATCK( 0x4000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em08_sub_10[] = {
	CROUCH_WAIT,
	ANSWER_WAIT,
	CMD_IF( IS_RANDOM_4 ),
		CMD_SPECIAL( 0x0850 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2850 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 11 ) */
const Uint16 em08_sub_11[] = {
	CMD_IF( IS_CHANCE( 4 ) ),
		CMD_IF( IS_CHANCE( 4 ) ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0830 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_CHANCE( 4 ) ),
			CMD_SPECIAL( 0x0840 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2840 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 12 ) */
const Uint16 em08_sub_12[] = {
	CMD_IF( IS_RANDOM ),
		CMD_JUMP( 0x4200, 0x0102, 1 ),
	CMD_ELSE,
		CMD_JUMP( 0x4600, 0x0102, 1 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 13 ) */
const Uint16 em08_sub_13[] = {
	CMD_IF( IS_RANDOM ),
		CMD_JUMP( 0x4200, 0x0102, 26 ),
	CMD_ELSE,
		CMD_JUMP( 0x4600, 0x0102, 26 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 14 ) */
const Uint16 em08_sub_14[] = {
	CMD_IF( IS_MAX ),
		CMD_IF( IS_LEVEL_LE( 20 ) ),
			CMD_WAIT( 8 ),
		CMD_ENDIF,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x2810 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x2840 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x2850 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};
