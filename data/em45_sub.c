/* Shin Gouki (a boss) (fighter 45): the computer's play, the scripts CMD_SUB runs and SUB_RETURN
   leaves. A part of EM2D_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em45_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em45_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em45_sub_tbl[];
extern const Uint16 em45_sub_00[], em45_sub_01[], em45_sub_02[], em45_sub_03[], em45_sub_04[], em45_sub_05[],
	em45_sub_06[], em45_sub_07[], em45_sub_08[], em45_sub_09[], em45_sub_10[], em45_sub_11[], em45_sub_12[],
	em45_sub_13[], em45_sub_14[], em45_sub_15[], em45_sub_16[], em45_sub_17[], em45_sub_18[], em45_sub_19[],
	em45_sub_20[], em45_sub_21[], em45_sub_22[], em45_sub_23[], em45_sub_24[], em45_sub_25[], em45_sub_26[],
	em45_sub_27[];

const Uint16 *const em45_sub_tbl[] = {
	em45_sub_00, em45_sub_01, em45_sub_02, em45_sub_03,
	em45_sub_04, em45_sub_05, em45_sub_06, em45_sub_07,
	em45_sub_08, em45_sub_09, em45_sub_10, em45_sub_11,
	em45_sub_12, em45_sub_13, em45_sub_14, em45_sub_15,
	em45_sub_16, em45_sub_17, em45_sub_18, em45_sub_19,
	em45_sub_20, em45_sub_21, em45_sub_22, em45_sub_23,
	em45_sub_24, em45_sub_25, em45_sub_26, em45_sub_27,
};

/* CMD_SUB( 0 ) */
const Uint16 em45_sub_00[] = {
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
const Uint16 em45_sub_01[] = {
	CMD_SPECIAL( 0x0820 ),
	CMD_IF( IS_EM_DOWN ),
		CMD_IF( IS_NEAR( 80 ) ),
			CMD_WAIT( 4 ),
			CMD_SPECIAL( 0x2800 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 2 ) */
const Uint16 em45_sub_02[] = {
	CMD_IF( IS_EM_RISE ),
		CMD_JUMP( 0x0200, 0x0101, 112 ),
	CMD_ELSE,
		CMD_JUMP( 0x0600, 0x0001, 112 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ) */
const Uint16 em45_sub_03[] = {
	CMD_JUMP( 0x4c30, 0x0101, 128 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 4 ) */
const Uint16 em45_sub_04[] = {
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
					CMD_IF( IS_RANDOM ),
						CMD_MAX( 0x0000 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 5 ) */
const Uint16 em45_sub_05[] = {
	CMD_JUMP( 0x4600, 0x0101, 112 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 6 ) */
const Uint16 em45_sub_06[] = {
	CMD_JUMP( 0x4600, 0x0001, 176 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em45_sub_07[] = {
	CMD_JUMP( 0x4840, 0xff01, 176 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em45_sub_08[] = {
	CMD_JUMP( 0x4840, 0x0101, 208 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em45_sub_09[] = {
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

/* CMD_SUB( 10 ) */
const Uint16 em45_sub_10[] = {
	CMD_JUMP( 0x4840, 0xff02, 8 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 11 ) */
const Uint16 em45_sub_11[] = {
	CMD_JUMP( 0x4840, 0x0102, 8 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em45_sub_12[] = {
	CMD_JUMP( 0x4840, 0x0002, 14 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 13 ) */
const Uint16 em45_sub_13[] = {
	CMD_JUMP( 0x4840, 0x0002, 16 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 14 ) */
const Uint16 em45_sub_14[] = {
	CMD_JUMP( 0x4840, 0x0102, 16 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 15 ) */
const Uint16 em45_sub_15[] = {
	CMD_JUMP( 0x0840, 0x0102, 20 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 16 ) */
const Uint16 em45_sub_16[] = {
	CMD_JUMP( 0x0600, 0x0002, 1 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 17 ) */
const Uint16 em45_sub_17[] = {
	CMD_JUMP( 0x0602, 0x0102, 20 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 18 ) */
const Uint16 em45_sub_18[] = {
	CMD_SPECIAL( 0x48a0 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 19 ) */
const Uint16 em45_sub_19[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x48a0 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x4810 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 20 ) */
const Uint16 em45_sub_20[] = {
	CMD_IF( IS_LEVEL_LE( 16 ) ),
		CMD_SUPER( 0x1050 ),
	CMD_ELSE,
		CMD_SUPER( 0x3050 ),
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 21 ) */
const Uint16 em45_sub_21[] = {
	CMD_SPECIAL( 0x0810 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 22 ) */
const Uint16 em45_sub_22[] = {
	CMD_SPECIAL( 0x2810 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 23 ) */
const Uint16 em45_sub_23[] = {
	CMD_SPECIAL( 0x4810 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 24 ) */
const Uint16 em45_sub_24[] = {
	CMD_IF( IS_NEAR( 96 ) ),
		CMD_IF( IS_NEAR( 48 ) ),
			CMD_SPECIAL( 0x0820 ),
		CMD_ELSE,
			CMD_SPECIAL( 0x2820 ),
		CMD_ENDIF,
	CMD_ELSE,
		CMD_SPECIAL( 0x4820 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 25 ) */
const Uint16 em45_sub_25[] = {
	CMD_SUPER( 0x3070 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 26 ) */
const Uint16 em45_sub_26[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SUPER( 0x50b0 ),
	CMD_ELSE,
		CMD_SUPER( 0x48c0 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 27 ) */
const Uint16 em45_sub_27[] = {
	CMD_IF( IS_EM_CROUCH ),
		CMD_SPECIAL( 0x08e0 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x08d0 ),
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
	SUB_RETURN,
};
