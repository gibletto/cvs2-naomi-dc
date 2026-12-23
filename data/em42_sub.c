/* Hibiki (fighter 42): the computer's play, the scripts CMD_SUB runs and SUB_RETURN leaves. A part
   of EM2A_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em42_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em42_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em42_sub_tbl[];
extern const Uint16 em42_sub_00[], em42_sub_01[], em42_sub_02[], em42_sub_03[], em42_sub_04[], em42_sub_05[],
	em42_sub_06[], em42_sub_07[], em42_sub_08[], em42_sub_09[], em42_sub_10[], em42_sub_11[], em42_sub_12[],
	em42_sub_13[];

const Uint16 *const em42_sub_tbl[] = {
	em42_sub_00, em42_sub_01, em42_sub_02, em42_sub_03,
	em42_sub_04, em42_sub_05, em42_sub_06, em42_sub_07,
	em42_sub_08, em42_sub_09, em42_sub_10, em42_sub_11,
	em42_sub_12, em42_sub_13,
};

/* CMD_SUB( 0 ) */
const Uint16 em42_sub_00[] = {
	ANSWER_START,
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
				CMD_IF( IS_RANDOM_4 ),
					CMD_GUARD,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 16 ) ),
					CMD_IF( IS_CHANCE( 14 ) ),
						CMD_GUARD,
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_LEVEL_LE( 20 ) ),
						CMD_IF( IS_CHANCE( 18 ) ),
							CMD_GUARD,
						CMD_ENDIF,
					CMD_ELSE,
						CMD_IF( IS_LEVEL_LE( 24 ) ),
							CMD_IF( IS_CHANCE( 24 ) ),
								CMD_GUARD,
							CMD_ENDIF,
						CMD_ELSE,
							CMD_IF( IS_LEVEL_LE( 28 ) ),
								CMD_IF( IS_CHANCE( 26 ) ),
									CMD_GUARD,
								CMD_ENDIF,
							CMD_ELSE,
								CMD_IF( IS_CHANCE( 30 ) ),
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
	ANSWER_STOP,
	SUB_RETURN,
};

/* CMD_SUB( 1 ) */
const Uint16 em42_sub_01[] = {
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 64 ),
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ELSE,
			CMD_ATCK( 0x0000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 2 ) */
const Uint16 em42_sub_02[] = {
	CMD_IF( IS_NEAR( 40 ) ),
		CMD_IF( IS_EM_ATCK_OUT ),
			CMD_IF( IS_RANDOM ),
				CMD_THROW( 0x0000 ),
			CMD_ELSE,
				CMD_THROW( 0x0100 ),
			CMD_ENDIF,
			CMD_IF( IS_GROOVE( 3 ) ),
				CMD_CHARGE( 64 ),
			CMD_ELSE,
				CMD_IF( IS_GROOVE( 4 ) ),
					CMD_MAX( 0x0000 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ) */
const Uint16 em42_sub_03[] = {
	CMD_IF( IS_EM_CROUCH ),
		CMD_SPECIAL( 0x4800 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x2800 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x4800 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 4 ) */
const Uint16 em42_sub_04[] = {
	CMD_IF( IS_NEAR( 64 ) ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x2810 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2810 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 5 ) */
const Uint16 em42_sub_05[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2820 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4820 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_HIT_37 ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_GAUGE( 48 ) ),
				CMD_SUPER( 0x5050 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x2800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 6 ) */
const Uint16 em42_sub_06[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2830 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0830 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4830 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em42_sub_07[] = {
	CMD_IF( IS_EM_SHOT ),
		EM_SHOT_WAIT( 64 ),
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0840 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x0841 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x0842 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_EM_ATCK ),
			CMD_IF( IS_RANDOM ),
				CMD_SPECIAL( 0x0840 ),
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x0841 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x0842 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 8 ) */
const Uint16 em42_sub_08[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SUPER( 0x3050 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x5050 ),
		CMD_ELSE,
			CMD_SUPER( 0x1050 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em42_sub_09[] = {
	CMD_SUPER( 0x5060 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em42_sub_10[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SUPER( 0x5072 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x5070 ),
		CMD_ELSE,
			CMD_SUPER( 0x5071 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 11 ) */
const Uint16 em42_sub_11[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2000 ),
			CMD_ELSE,
				CMD_ATCK( 0x2400 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2100 ),
			CMD_ELSE,
				CMD_ATCK( 0x2500 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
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
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em42_sub_12[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2000 ),
			CMD_ELSE,
				CMD_ATCK( 0x2400 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2100 ),
			CMD_ELSE,
				CMD_ATCK( 0x2500 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_CHANCE( 28 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4400 ),
			CMD_ELSE,
				CMD_ATCK( 0x4500 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM_4 ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_ATCK( 0x4000 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 13 ) */
const Uint16 em42_sub_13[] = {
	CMD_IF( IS_CHANCE( 12 ) ),
		CMD_JUMP( 0x4600, 0x0102, 2 ),
	CMD_ELSE,
		CMD_JUMP( 0x4200, 0x0102, 2 ),
	CMD_ENDIF,
	SUB_RETURN,
};
