/* Yun (fighter 44): the computer's play, the scripts CMD_SUB runs and SUB_RETURN leaves. A part of
   EM2C_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em44_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em44_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em44_sub_tbl[];
extern const Uint16 em44_sub_00[], em44_sub_01[], em44_sub_02[], em44_sub_03[], em44_sub_04[], em44_sub_05[],
	em44_sub_06[], em44_sub_07[], em44_sub_08[], em44_sub_09[], em44_sub_10[], em44_sub_11[], em44_sub_12[],
	em44_sub_13[], em44_sub_14[], em44_sub_15[], em44_sub_16[], em44_sub_17[], em44_sub_18[], em44_sub_19[];

const Uint16 *const em44_sub_tbl[] = {
	em44_sub_00, em44_sub_01, em44_sub_02, em44_sub_03,
	em44_sub_04, em44_sub_05, em44_sub_06, em44_sub_07,
	em44_sub_08, em44_sub_09, em44_sub_10, em44_sub_11,
	em44_sub_12, em44_sub_13, em44_sub_14, em44_sub_15,
	em44_sub_03, em44_sub_16, em44_sub_17, em44_sub_18,
	em44_sub_19,
};

/* CMD_SUB( 0 ) */
const Uint16 em44_sub_00[] = {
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
const Uint16 em44_sub_01[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x0000 ),
			CMD_ATCK( 0x2400 ),
		CMD_ELSE,
			ATCK_REQ( 0x0400 ),
			CMD_ATCK( 0x0400 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			ATCK_REQ( 0x0100 ),
			CMD_ATCK( 0x0100 ),
		CMD_ELSE,
			ATCK_REQ( 0x0500 ),
			CMD_ATCK( 0x0500 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 2 ) */
const Uint16 em44_sub_02[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_IF( IS_RANDOM ),
					CMD_ATCK( 0x2400 ),
				CMD_ELSE,
					CMD_ATCK( 0x2404 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_ATCK( 0x0000 ),
				CMD_ATCK( 0x2000 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x2500 ),
			CMD_ELSE,
				CMD_ATCK( 0x0100 ),
				CMD_ATCK( 0x2100 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4400 ),
			CMD_ELSE,
				CMD_ATCK( 0x4000 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4500 ),
			CMD_ELSE,
				CMD_ATCK( 0x4100 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ), CMD_SUB( 16 ) */
const Uint16 em44_sub_03[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_JUMP( 0x2600, 0x0102, 28 ),
	CMD_ELSE,
		CMD_JUMP( 0x4606, 0x0102, 26 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 4 ) */
const Uint16 em44_sub_04[] = {
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_IF( IS_EM_ATCK_OUT ),
			CMD_IF( IS_RANDOM_4 ),
				CMD_SPECIAL( 0x0840 ),
				CMD_IF( IS_LEVEL_GE( 16 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x2800 ),
					CMD_ELSE,
						CMD_IF( IS_GAUGE( 48 ) ),
							CMD_SUPER( 0x1080 ),
						CMD_ELSE,
							CMD_SPECIAL( 0x2830 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_THROW( 0x0000 ),
				CMD_ELSE,
					CMD_THROW( 0x0100 ),
				CMD_ENDIF,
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
	SUB_RETURN,
};

/* CMD_SUB( 5 ) */
const Uint16 em44_sub_05[] = {
	CMD_IF( IS_CHANCE( 26 ) ),
		CMD_IF( IS_RANDOM_4 ),
			ATCK_REQ( 0x0100 ),
			CMD_ATCK( 0x0100 ),
		CMD_ELSE,
			ATCK_REQ( 0x0500 ),
			CMD_ATCK( 0x0500 ),
		CMD_ENDIF,
	CMD_ELSE,
		ATCK_REQ( 0x0000 ),
		CMD_ATCK( 0x0000 ),
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 6 ) */
const Uint16 em44_sub_06[] = {
	CMD_IF( IS_LEVEL_LE( 16 ) ),
		CMD_SUPER( 0x1050 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x3050 ),
		CMD_ELSE,
			CMD_SUPER( 0x5050 ),
		CMD_ENDIF,
	CMD_ENDIF,
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_IF( IS_EM_DOWN ),
			CMD_CHARGE( 64 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 7 ) */
const Uint16 em44_sub_07[] = {
	CMD_SUPER( 0x5060 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em44_sub_08[] = {
	CMD_IF( IS_LEVEL_LE( 16 ) ),
		CMD_SUPER( 0x1080 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SUPER( 0x3080 ),
		CMD_ELSE,
			CMD_SUPER( 0x5080 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 9 ) */
const Uint16 em44_sub_09[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2800 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4800 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4800 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em44_sub_10[] = {
	CMD_IF( IS_NEAR( 80 ) ),
		CMD_JUMP( 0x4606, 0x0002, 28 ),
	CMD_ELSE,
		CMD_JUMP( 0x4606, 0x0102, 28 ),
	CMD_ENDIF,
	CMD_IF( IS_LEVEL_GE( 16 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_WAIT( 1 ),
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2000 ),
				CMD_ATCK( 0x4000 ),
				CMD_ATCK( 0x4008 ),
			CMD_ELSE,
				CMD_SPECIAL( 0x2800 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 11 ) */
const Uint16 em44_sub_11[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2820 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4820 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0820 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em44_sub_12[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2830 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4830 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x0830 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 13 ) */
const Uint16 em44_sub_13[] = {
	CMD_ATCK( 0x4100 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 14 ) */
const Uint16 em44_sub_14[] = {
	CMD_IF( IS_CHANCE( 24 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x4500 ),
			CMD_ELSE,
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x2500 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_ATCK( 0x2500 ),
			CMD_ATCK( 0x4500 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_CHANCE( 20 ) ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x4000 ),
		CMD_ELSE,
			ATCK_REQ( 0x0500 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x4000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 15 ) */
const Uint16 em44_sub_15[] = {
	CMD_IF( IS_CHANCE( 2 ) ),
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x0200, 0x0102, 1 ),
		CMD_ELSE,
			CMD_JUMP( 0x0600, 0x0102, 1 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_JUMP( 0x4200, 0x0102, 1 ),
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 1 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 17 ) */
const Uint16 em44_sub_16[] = {
	CMD_ATCK( 0x4500 ),
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CMD_IF( IS_GROOVE( 4 ) ),
				CMD_MAX( 0x0000 ),
			CMD_ELSE,
				CROUCH_WAIT,
				CMD_ATCK( 0x0100 ),
				CMD_ATCK( 0x0100 ),
				CMD_WAIT( 24 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 18 ) */
const Uint16 em44_sub_17[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2810 ),
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_SPECIAL( 0x4810 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x4810 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 19 ) */
const Uint16 em44_sub_18[] = {
	CMD_JUMP( 0x5090, 0x0002, 10 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 20 ) */
const Uint16 em44_sub_19[] = {
	CMD_IF( IS_MAX ),
		CMD_IF( IS_LEVEL_GE( 20 ) ),
			CMD_IF( IS_NEAR( 64 ) ),
				CMD_IF( IS_GAUGE( 144 ) ),
					CMD_JUMP( 0x5090, 0x0002, 10 ),
				CMD_ELSE,
					CMD_IF( IS_GAUGE( 96 ) ),
						CMD_SUPER( 0x1080 ),
					CMD_ELSE,
						CMD_IF( IS_RANDOM ),
							CMD_SPECIAL( 0x2830 ),
						CMD_ELSE,
							CMD_SPECIAL( 0x2820 ),
						CMD_ENDIF,
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x2810 ),
				CMD_ELSE,
					CMD_JUMP( 0x4606, 0x0002, 28 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_WAIT( 8 ),
			CMD_IF( IS_NEAR( 64 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x2830 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x2820 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x2810 ),
				CMD_ELSE,
					CMD_JUMP( 0x4606, 0x0002, 28 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};
