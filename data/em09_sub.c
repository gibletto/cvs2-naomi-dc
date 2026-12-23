/* Sagat (fighter 09): the computer's play, the scripts CMD_SUB runs and SUB_RETURN leaves. A part
   of EM09_DAT.BIN on the Dreamcast; PL_ADRS's bin_eml points here.

   em09_sub_tbl  a script for each number CMD_SUB takes (em_readc)
   em09_sub_NN   a script, in cpu_cmd.h's commands: first what it does when the fighter gets up
                 (RC_), last the command that says what runs next (GO_, or SUB_RETURN), then
                 CMD_FILL to four bytes */
#include "work.h"
#include "cpu_cmd.h"

extern const Uint16 *const em09_sub_tbl[];
extern const Uint16 em09_sub_00[], em09_sub_01[], em09_sub_02[], em09_sub_03[], em09_sub_04[], em09_sub_05[],
	em09_sub_06[], em09_sub_07[], em09_sub_08[], em09_sub_09[], em09_sub_10[], em09_sub_11[], em09_sub_12[],
	em09_sub_13[], em09_sub_14[], em09_sub_15[], em09_sub_16[];

const Uint16 *const em09_sub_tbl[] = {
	em09_sub_00, em09_sub_01, em09_sub_02, em09_sub_03,
	em09_sub_04, em09_sub_05, em09_sub_06, em09_sub_07,
	em09_sub_08, em09_sub_09, em09_sub_10, em09_sub_11,
	em09_sub_12, em09_sub_13, em09_sub_14, em09_sub_15,
	em09_sub_16,
};

/* CMD_SUB( 0 ) */
const Uint16 em09_sub_00[] = {
	CMD_IF( IS_NEAR( 48 ) ),
		CMD_IF( IS_CHANCE( 4 ) ),
			CMD_ROLL,
		CMD_ELSE,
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
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 1 ) */
const Uint16 em09_sub_01[] = {
	CMD_IF( IS_HIT_37 ),
		CMD_IF( IS_EM_DOWN ),
			CMD_IF( IS_GROOVE( 3 ) ),
				CMD_IF( IS_RANDOM_4 ),
					CMD_CHARGE( 64 ),
				CMD_ELSE,
					CMD_CHARGE( 48 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_GROOVE( 4 ) ),
					CMD_MAX( 0x0000 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 2 ) */
const Uint16 em09_sub_02[] = {
	CMD_IF( IS_RANDOM ),
		CMD_IF( IS_RANDOM ),
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x2000 ),
			CMD_ELSE,
				CMD_ATCK( 0x2400 ),
			CMD_ENDIF,
		CMD_ELSE,
			CMD_IF( IS_RANDOM ),
				CMD_ATCK( 0x4000 ),
			CMD_ELSE,
				CMD_ATCK( 0x4400 ),
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ELSE,
		CMD_IF( IS_RANDOM ),
			CMD_ATCK( 0x0000 ),
		CMD_ELSE,
			CMD_ATCK( 0x0400 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 3 ) */
const Uint16 em09_sub_03[] = {
	CMD_IF( IS_GROOVE( 3 ) ),
		CMD_CHARGE( 48 ),
	CMD_ELSE,
		CMD_IF( IS_GROOVE( 4 ) ),
			CMD_MAX( 0x0000 ),
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};

/* CMD_SUB( 4 ) */
const Uint16 em09_sub_04[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0800 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2800 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 5 ) */
const Uint16 em09_sub_05[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2800 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x4800 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 6 ) */
const Uint16 em09_sub_06[] = {
	CMD_SPECIAL( 0x4800 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 7 ) */
const Uint16 em09_sub_07[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0820 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2820 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 8 ) */
const Uint16 em09_sub_08[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x2820 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x4820 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 9 ) */
const Uint16 em09_sub_09[] = {
	CMD_IF( IS_RANDOM ),
		CMD_SPECIAL( 0x0830 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x2830 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 10 ) */
const Uint16 em09_sub_10[] = {
	CMD_IF( IS_EM_CROUCH ),
		CMD_SPECIAL( 0x4820 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x4810 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 11 ) */
const Uint16 em09_sub_11[] = {
	CMD_IF( IS_EM_AIR ),
		CMD_SPECIAL( 0x4810 ),
	CMD_ELSE,
		CMD_SPECIAL( 0x4820 ),
	CMD_ENDIF,
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 12 ) */
const Uint16 em09_sub_12[] = {
	CMD_JUMP( 0x0000, 0x0100, 0 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 13 ) */
const Uint16 em09_sub_13[] = {
	CMD_JUMP( 0x0000, 0xff00, 0 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 14 ) */
const Uint16 em09_sub_14[] = {
	CMD_JUMP( 0x0600, 0x0102, 32 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 15 ) */
const Uint16 em09_sub_15[] = {
	CMD_JUMP( 0x2600, 0x0102, 32 ),
	SUB_RETURN, CMD_FILL,
};

/* CMD_SUB( 16 ) */
const Uint16 em09_sub_16[] = {
	CMD_IF( IS_MAX ),
		CMD_IF( IS_LEVEL_GE( 20 ) ),
			CMD_IF( IS_FAR( 128 ) ),
				CMD_IF( IS_GAUGE( 48 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_SUPER( 0x1080 ),
					CMD_ELSE,
						CMD_SUPER( 0x1070 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x2810 ),
					CMD_ELSE,
						CMD_SPECIAL( 0x2820 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_GAUGE( 48 ) ),
					CMD_IF( IS_RANDOM ),
						CMD_SUPER( 0x1050 ),
					CMD_ELSE,
						CMD_SUPER( 0x1060 ),
					CMD_ENDIF,
				CMD_ELSE,
					CMD_IF( IS_RANDOM ),
						CMD_SPECIAL( 0x2800 ),
					CMD_ELSE,
						CMD_SPECIAL( 0x2830 ),
					CMD_ENDIF,
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ELSE,
			CMD_WAIT( 8 ),
			CMD_IF( IS_FAR( 128 ) ),
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x2810 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x2820 ),
				CMD_ENDIF,
			CMD_ELSE,
				CMD_IF( IS_RANDOM ),
					CMD_SPECIAL( 0x2800 ),
				CMD_ELSE,
					CMD_SPECIAL( 0x2830 ),
				CMD_ENDIF,
			CMD_ENDIF,
		CMD_ENDIF,
	CMD_ENDIF,
	SUB_RETURN,
};
