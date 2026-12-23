/* Rugal (fighter 25): the computer's play, the scripts CMD_SUB runs and SUB_RETURN leaves. A part
   of EM19_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em25_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em25_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em25_sub_tbl[];
extern const Uint16 em25_sub_00[], em25_sub_01[], em25_sub_02[], em25_sub_03[], em25_sub_04[], em25_sub_05[],
	em25_sub_06[], em25_sub_07[], em25_sub_08[], em25_sub_09[], em25_sub_10[], em25_sub_11[], em25_sub_12[],
	em25_sub_13[], em25_sub_14[], em25_sub_15[], em25_sub_16[], em25_sub_17[], em25_sub_18[];

const Uint16 *const em25_sub_tbl[] = {
	em25_sub_00, em25_sub_01, em25_sub_02, em25_sub_03,
	em25_sub_04, em25_sub_05, em25_sub_06, em25_sub_07,
	em25_sub_08, em25_sub_09, em25_sub_10, em25_sub_11,
	em25_sub_12, em25_sub_13, em25_sub_14, em25_sub_15,
	em25_sub_16, em25_sub_17, em25_sub_18,
};

/* CMD_SUB( 0 ) */
const Uint16 em25_sub_00[] = {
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
const Uint16 em25_sub_01[] = {
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_HIT_37 ),
			CMD_IF( IS_EM_DOWN ),
				CMD_IF( IS_RANDOM_4 ),
					CMD_CHARGE( 64 ),
				CMD_ELSE,
					CMD_CHARGE( 48 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ELSE,
			CMD_IF( IS_EM_DOWN ),
				CMD_SPECIAL( 0x08a0 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 2 ) */
const Uint16 em25_sub_02[] = {
	CMD_IF( IS_EM_SHOT ),
		CMD_IF( IS_EM_SHOT_FAR( 128 ) ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 3 ) */
const Uint16 em25_sub_03[] = {
	CMD_IF( IS_EM_AIR ),
		CMD_IF( IS_EM_JUMP_F ),
			CMD_IF( IS_NEAR( 128 ) ),
				CMD_SPECIAL( 0x0830 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_EM_JUMP_V ),
				CMD_IF( IS_NEAR( 112 ) ),
					CMD_SPECIAL( 0x0830 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_IF( IS_NEAR( 48 ) ),
						CMD_IF( IS_EM_RISE ),
							CMD_SPECIAL( 0x2830 ),
						CMD_ENDIF,
					CMD_ELSE,
						CMD_IF( IS_FAR( 128 ) ),
							CMD_IF( IS_CHANCE( 12 ) ),
								CMD_SPECIAL( 0x0800 ),
							CMD_ENDIF,
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 4 ) */
const Uint16 em25_sub_04[] = {
	CMD_IF( IS_CHANCE( 28 ) ),
		CMD_IF( IS_CHANCE( 3 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x0200, 0x0102, 34 ),
			CMD_ELSE,
				CMD_JUMP( 0x4200, 0x0102, 35 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 36 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_CHANCE( 6 ) ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x0200, 0x0102, 8 ),
			CMD_ELSE,
				CMD_JUMP( 0x0600, 0x0102, 8 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 21 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 5 ) */
const Uint16 em25_sub_05[] = {
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_IF( IS_EM_ATCK_OUT ),
			CMD_IF( IS_RANDOM ),
				CMD_THROW( 0x0000 ),
			CMD_ELSE,
				CMD_THROW( 0x0100 ),
			CMD_ENDIF,
			CMD_IF( IS_GROOVE( 3 ) ),
				CMD_CHARGE( 64 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 6 ) */
const Uint16 em25_sub_06[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0830 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x0840 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CMD_IF( IS_GROOVE( 4 ) ),
				CMD_MAX( 0x0000 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em25_sub_07[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_NEAR( 48 ) ),
			CMD_IF( IS_EM_ATCK_OUT ),
				CMD_IF( IS_RANDOM ),
					CMD_THROW( 0x0000 ),
				CMD_ELSE,
					CMD_THROW( 0x0100 ),
				CMD_ENDIF,
				CMD_IF( IS_GROOVE( 3 ) ),
					CMD_CHARGE( 64 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x0830 ),
		CMD_ELSE,
			CMD_IF( IS_GAUGE( 96 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SUPER( 0x1070 ),
				CMD_ELSE,
					CMD_SUPER( 0x1090 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x0830 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x2840 ),
				CMD_ENDIF,
				CMD_IF( IS_EM_DOWN ),
					CMD_IF( IS_GROOVE( 3 ) ),
						CMD_CHARGE( 64 ),
					CMD_ELSE,
						CMD_IF( IS_GROOVE( 4 ) ),
							CMD_MAX( 0x0000 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em25_sub_08[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x0200, 0x0102, 8 ),
		CMD_ELSE,
			CMD_JUMP( 0x0600, 0x0102, 8 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0102, 3 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 3 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em25_sub_09[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x0200, 0x0002, 8 ),
		CMD_ELSE,
			CMD_JUMP( 0x0600, 0x0002, 8 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0002, 3 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0002, 3 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em25_sub_10[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0830 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2830 ),
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 11 ) */
const Uint16 em25_sub_11[] = {
	CMD_IF( IS_LEVEL_LE( 16 ) ),
		CMD_SUPER( 0x1090 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x3090 ),
		CMD_ELSE,
			CMD_SUPER( 0x5090 ),
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em25_sub_12[] = {
	CMD_IF( IS_RANDOM ),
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

/* CMD_SUB( 13 ) */
const Uint16 em25_sub_13[] = {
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
				CMD_ATCK( 0x4000 ),
			CMD_ELSE,
				CMD_ATCK( 0x4400 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4100 ),
			CMD_ELSE,
				CMD_ATCK( 0x4500 ),
				CMD_IF( IS_GROOVE( 3 ) ),
					CMD_IF( IS_EM_DOWN ),
						CMD_CHARGE( 64 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 14 ) */
const Uint16 em25_sub_14[] = {
	CMD_ATCK( 0x4500 ),
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_HIT_37 ),
			CMD_IF( IS_EM_DOWN ),
				CMD_CHARGE( 64 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 15 ) */
const Uint16 em25_sub_15[] = {
	CMD_IF( IS_LEVEL_LE( 16 ) ),
		CMD_SUPER( 0x1070 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x3070 ),
		CMD_ELSE,
			CMD_SUPER( 0x5070 ),
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 16 ) */
const Uint16 em25_sub_16[] = {
	CMD_SPECIAL( 0x2800 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 17 ) */
const Uint16 em25_sub_17[] = {
	CMD_SPECIAL( 0x0810 ),
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 18 ) */
const Uint16 em25_sub_18[] = {
	CMD_GUARD,
	ONE_WAIT,
	SUB_RETURN,
};
