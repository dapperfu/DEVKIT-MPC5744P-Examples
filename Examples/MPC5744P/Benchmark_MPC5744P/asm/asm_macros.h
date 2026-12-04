/*
 * asm_macros.h - The instructions that differ between VLE and Book E code,
 * so that one assembly source builds for both (VLE=1 and VLE=0).
 */
#ifndef ASM_MACROS_H_
#define ASM_MACROS_H_

#ifdef __VLE__
#define LOAD_ADDR(reg, sym)     e_lis reg, sym@h ; e_or2i reg, sym@l
#define LOAD_WORD(reg, off, base) e_lwz reg, off(base)
#define LOOP(label)             e_bdnz label
#define RETURN                  se_blr
#define ISYNC                   se_isync
#define OR_HIGH(reg, value)     e_or2is reg, value
#else
#define LOAD_ADDR(reg, sym)     lis reg, sym@h ; ori reg, reg, sym@l
#define LOAD_WORD(reg, off, base) lwz reg, off(base)
#define LOOP(label)             bdnz label
#define RETURN                  blr
#define ISYNC                   isync
#define OR_HIGH(reg, value)     oris reg, reg, value
#endif

#endif /* ASM_MACROS_H_ */
