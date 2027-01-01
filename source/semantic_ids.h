#ifndef SEMANTIC_IDS_H
#define SEMANTIC_IDS_H

/*
 * SDL-free identifiers shared by gameplay and pure execution modules.
 * aux.h and code_line_cl.h re-export these definitions.
 */

// For values not assigned
#define NO_VALUE (-2147483647)

enum instructions{
	INVALID_INSTRUCTION,
	INSTRUCTION_MIN,
	MOV,
	ADD,
	LABEL,
	JMP,
	CMP,
	JE,
	JNE,
	INSTRUCTION_MAX
};

enum operands{
	INVALID_OPERAND,
	OP1,
	OP2,
	BOTH_OPERANDS,
	NO_OPERAND,
	REG_MIN,
	RAX,
	RBX,
	RCX,
	RDX,
	RDI,
	REG_MAX,
	FLAG_MIN,
	ZF,
	FLAG_MAX,
	MEMORY_MIN,
	MEMORY_MAX,
	BUF_MIN,
	IB,
	OB,
	BUF_MAX,
	IMM_MIN,
	IMMUP0,
	IMMUP1,
	IMMUP2,
	IMMUP3,
	IMMUP4,
	IMMUP5, 
	IMMUP6, 
	IMMUP7,
	IMMUP8,
	IMMUP9,
	IMMUP10,
	IMMUP_1,
	IMMUP_2,
	IMMUP_3,
	IMMUP_4,
	IMMUP_5, 
	IMMUP_6, 
	IMMUP_7,
	IMMUP_8,
	IMMUP_9,
	IMMDO0,
	IMMDO1,
	IMMDO2,
	IMMDO3,
	IMMDO4,
	IMMDO5, 
	IMMDO6, 
	IMMDO7,
	IMMDO8,
	IMMDO9,
	IMM_MAX,
	RGBOX_MIN,
	IBOX,
	OBOX,
	RGBOX_MAX,
};

#endif
