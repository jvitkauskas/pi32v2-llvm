/* setjmp and longjmp for pi32v2. A function keeps r4-r15, sp and its return address (pi32v2-isa docs/ABI.md);
 * jmp_buf holds them in that order, 14 words (libraries.py sets _JBLEN).
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

	.section .text.setjmp,"ax"
	.p2align 1
	.globl setjmp
	.type setjmp,@function
setjmp:
	r1 = sp
	r2 = rets
	[r0+48] = r1
	[r0+52] = r2
	[r0+] = {r15-r4}
	r0 = 0
	rts
	.size setjmp, . - setjmp

	.section .text.longjmp,"ax"
	.p2align 1
	.globl longjmp
	.type longjmp,@function
longjmp:
	r2 = [r0+48]
	r3 = [r0+52]
	{r15-r4} = [r0+]
	if (r1 != 0) goto 1f
	r1 = 1				/* setjmp never returns 0 for a longjmp */
1:	sp = r2
	rets = r3
	r0 = r1
	rts
	.size longjmp, . - longjmp
