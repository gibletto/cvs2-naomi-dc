/* Nakoruru (fighter 30): the computer's play, the scripts CMD_SUB runs and SUB_RETURN leaves. A
   part of EM1E_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em30_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em30_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em30_sub_tbl[];
extern const Uint16 em30_sub_00[], em30_sub_01[], em30_sub_02[], em30_sub_03[], em30_sub_04[], em30_sub_05[],
	em30_sub_06[], em30_sub_07[], em30_sub_08[], em30_sub_09[], em30_sub_10[], em30_sub_11[], em30_sub_12[],
	em30_sub_13[], em30_sub_14[], em30_sub_15[], em30_sub_16[], em30_sub_17[], em30_sub_18[];

const Uint16 *const em30_sub_tbl[] = {
	em30_sub_00, em30_sub_01, em30_sub_02, em30_sub_03,
	em30_sub_04, em30_sub_05, em30_sub_06, em30_sub_07,
	em30_sub_08, em30_sub_09, em30_sub_10, em30_sub_11,
	em30_sub_12, em30_sub_13, em30_sub_14, em30_sub_15,
	em30_sub_16, em30_sub_17, em30_sub_18,
};

/* CMD_SUB( 0 ) */
const Uint16 em30_sub_00[] = {
	CMD_IF( IS_LEVEL_LE( 4 ) ),
		CMD_IF( IS_CHANCE( 4 ) ),
			CMD_GUARD,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_LEVEL_LE( 8 ) ),
			CMD_IF( IS_RANDOM_4 ),
				CMD_GUARD,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_LEVEL_LE( 12 ) ),
				CMD_IF( IS_CHANCE( 12 ) ),
					CMD_GUARD,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_LEVEL_LE( 16 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_GUARD,
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_LEVEL_LE( 20 ) ),
						CMD_IF( IS_CHANCE( 20 ) ),
							CMD_GUARD,
						CMD_ENDIF,
					CMD_ELSE,
						CMD_IF( IS_LEVEL_LE( 24 ) ),
							CMD_IF( IS_CHANCE( 24 ) ),
								CMD_GUARD,
							CMD_ENDIF,
						CMD_ELSE,
							CMD_IF( IS_LEVEL_LE( 28 ) ),
								CMD_IF( IS_CHANCE( 28 ) ),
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
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 1 ) */
const Uint16 em30_sub_01[] = {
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

/* CMD_SUB( 2 ) */
const Uint16 em30_sub_02[] = {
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
			CMD_IF( IS_CHANCE( 4 ) ),
				CMD_ATCK( 0x4106 ),
			CMD_ELSE,
				CMD_ATCK( 0x4500 ),
				CMD_IF( IS_EM_DOWN ),
					CMD_IF( IS_GROOVE( 3 ) ),
						CMD_CHARGE( 64 ),
					CMD_ELSE,
						CROUCH_WAIT,
						CMD_WAIT( 48 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ) */
const Uint16 em30_sub_03[] = {
	CMD_IF( IS_CHANCE( 28 ) ),
		CMD_IF( IS_RANDOM_4 ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x0200, 0x0102, 24 ),
			CMD_ELSE,
				CMD_JUMP( 0x0600, 0x0102, 24 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 32 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM_4 ),
			CMD_IF( IS_RANDOM ),
				CMD_JUMP( 0x0200, 0x0102, 20 ),
			CMD_ELSE,
				CMD_JUMP( 0x0600, 0x0102, 20 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_JUMP( 0x4600, 0x0102, 24 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 4 ) */
const Uint16 em30_sub_04[] = {
	CMD_IF( IS_NEAR( 48 ) ),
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

/* CMD_SUB( 5 ) */
const Uint16 em30_sub_05[] = {
	CMD_IF( IS_RANDOM ),
		ATCK_REQ( 0x0000 ),
		CMD_ATCK( 0x0000 ),
	CMD_ELSE,
		ATCK_REQ( 0x0500 ),
		CMD_ATCK( 0x0500 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 6 ) */
const Uint16 em30_sub_06[] = {
	CMD_IF( IS_LEVEL_LE( 20 ) ),
		CMD_SUPER( 0x1090 ),
	CMD_ELSE,
		CMD_IF( IS_LEVEL_LE( 24 ) ),
			CMD_SUPER( 0x3090 ),
		CMD_ELSE,
			CMD_SUPER( 0x5090 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em30_sub_07[] = {
	CMD_IF( IS_LIFE( 72 ) ),
		CMD_IF( IS_EM_LIFE_LOW ),
			CMD_IF( IS_CHANCE( 4 ) ),
				CMD_SUPER( 0x5020 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_CHANCE( 24 ) ),
				CMD_SUPER( 0x5020 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em30_sub_08[] = {
	CMD_IF( IS_NEAR( 224 ) ),
		CMD_SPECIAL( 0x0810 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2810 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em30_sub_09[] = {
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_SPECIAL( 0x0840 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2840 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em30_sub_10[] = {
	CMD_IF( IS_NEAR( 128 ) ),
		CMD_SPECIAL( 0x0830 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2830 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 11 ) */
const Uint16 em30_sub_11[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0830 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2830 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em30_sub_12[] = {
	CMD_IF( IS_NEAR( 160 ) ),
		CMD_SPECIAL( 0x0861 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2861 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 13 ) */
const Uint16 em30_sub_13[] = {
	CMD_IF( IS_NEAR( 160 ) ),
		CMD_SPECIAL( 0x0862 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2862 ),
	CMD_ENDIF,
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 14 ) */
const Uint16 em30_sub_14[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_IF( IS_RANDOM ),
			ATCK_REQ( 0x0000 ),
			CMD_ATCK( 0x0000 ),
			CMD_ATCK( 0x2000 ),
		CMD_ELSE,
			ATCK_REQ( 0x0500 ),
			CMD_ATCK( 0x0500 ),
			CMD_ATCK( 0x2500 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				ATCK_REQ( 0x0000 ),
				CMD_ATCK( 0x0000 ),
				CMD_ATCK( 0x4000 ),
			CMD_ELSE,
				CMD_ATCK( 0x0000 ),
				CMD_ATCK( 0x4000 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				ATCK_REQ( 0x0500 ),
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x4500 ),
			CMD_ELSE,
				CMD_ATCK( 0x0500 ),
				CMD_ATCK( 0x4500 ),
			CMD_ENDIF,
			CMD_IF( IS_EM_DOWN ),
				CMD_IF( IS_GROOVE( 3 ) ),
					CMD_CHARGE( 64 ),
				CMD_ELSE,
					CROUCH_WAIT,
					CMD_WAIT( 48 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 15 ) */
const Uint16 em30_sub_15[] = {
	CMD_IF( IS_CHANCE( 6 ) ),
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

/* CMD_SUB( 16 ) */
const Uint16 em30_sub_16[] = {
	CMD_JUMP( 0x4600, 0x0102, 32 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 17 ) */
const Uint16 em30_sub_17[] = {
	CMD_ATCK( 0x4500 ),
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_GROOVE( 3 ) ),
			CMD_CHARGE( 64 ),
		CMD_ELSE,
			CROUCH_WAIT,
			CMD_WAIT( 48 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 18 ) */
const Uint16 em30_sub_18[] = {
	CMD_IF( IS_RANDOM_4 ),
		CMD_IF( IS_CHANCE( 28 ) ),
			CMD_SPECIAL( 0x0840 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2840 ),
		CMD_ENDIF,
		CMD_IF( IS_EM_DOWN ),
			CMD_IF( IS_GROOVE( 3 ) ),
				CMD_CHARGE( 64 ),
			CMD_ELSE,
				CROUCH_WAIT,
				CMD_WAIT( 48 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_CHANCE( 28 ) ),
			CMD_ATCK( 0x4100 ),
		CMD_ELSE,
			CMD_JUMP( 0x4200, 0x0102, 1 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};
