#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"

// Test intent: the same bytes run at two different 16-bit alignments, with
// the branch predictor on.
//
// The 8 bytes at offset 0x100 of each code block below read two ways:
//
// - From 0x102: `bne t1, s1, -0x82` (target: offset 0x80).
// - From 0x100: a Zilsd `ld a0, 510(t2)` (or `ld a0, 510(t1)` in the second
//   block), whose upper halfword is the bne's lower halfword, followed by
//   `andi a3, ra, 0` at 0x104, whose lower halfword is the bne's upper
//   halfword.
//
// The code first jumps to 0x102, so the bne executes and is taken. Then it
// reaches 0x100 by sequential execution from 0x0fc and runs the ld, the andi,
// and `auipc a5, 0` at 0x108. The ld should load the doubleword once, and the
// auipc should return its own address. As a control, each block is also run
// entering at 0x0fc directly, without executing the bne first.

/*EXPECTED-OUTPUT***************************************************************

ld with base register t2, entered at 0x0fc
a0     = aaaa0001
a1     = bbbb0002
auipc  = block + 0x108
ld with base register t2, after the bne at 0x102
a0     = aaaa0001
a1     = bbbb0002
auipc  = block + 0x108
ld with base register t1, entered at 0x0fc
a0     = aaaa0001
a1     = bbbb0002
auipc  = block + 0x108
ld with base register t1, after the bne at 0x102
a0     = aaaa0001
a1     = bbbb0002
auipc  = block + 0x108

*******************************************************************************/

// result[0]: auipc value, result[1]: a0, result[2]: a1, result[3]: set if the
// branch target was reached a second time
volatile uint32_t result[4];

uint32_t ld_data[2] __attribute__((aligned(8))) = {0xaaaa0001u, 0xbbbb0002u};

// a0: value for the ld's base register (address of ld_data - 510)
// a1: &result
// a2: 1 to run the bne at 0x102 first, 0 to start at 0x0fc (control)
#define PPB_BLOCK(name, base_reg, x_lo) \
".pushsection .text." name ", \"ax\", @progbits\n" \
".option push\n" \
".option norvc\n" \
".option norelax\n" \
".balign 256\n" \
".global " name "\n" \
name ":\n" \
"	addi sp, sp, -16\n" \
"	sw s1, 0(sp)\n" \
"	mv a4, a1\n" \
"	li t1, 5\n" /* t1 != s1, so the bne is taken */ \
"	mv " base_reg ", a0\n" \
"	li s1, 0\n" \
"	li a0, 0x1111\n" \
"	li a1, 0x2222\n" \
"	li a3, 0x3333\n" \
"	li t3, 0\n" \
"	la t0, " name " + 0x102\n" \
"	bnez a2, 4f\n" \
"	la t0, " name " + 0xfc\n" \
"4:\n" \
"	jr t0\n" \
".org 0x80\n" \
/* Branch target of the bne */ \
"	addi t3, t3, 1\n" \
"	li t4, 1\n" \
"	bne t3, t4, 2f\n" \
"	j 1f\n" \
"2:\n" \
"	sw t3, 12(a4)\n" \
"	j 3f\n" \
".org 0xfc\n" \
"1:\n" \
"	nop\n" \
".org 0x100\n" \
"	.half " x_lo ", 0x1fe3, 0xf693, 0x0000\n" \
"	auipc a5, 0\n" \
"	sw a5, 0(a4)\n" \
"	sw a0, 4(a4)\n" \
"	sw a1, 8(a4)\n" \
"3:\n" \
"	lw s1, 0(sp)\n" \
"	addi sp, sp, 16\n" \
"	ret\n" \
".option pop\n" \
".popsection\n"

// ld a0, 510(t2): rs1 = x7
asm (PPB_BLOCK("ppb_block_t2", "t2", "0xb503"));
// ld a0, 510(t1): rs1 = x6
asm (PPB_BLOCK("ppb_block_t1", "t1", "0x3503"));

extern char ppb_block_t2[], ppb_block_t1[];

static bool all_ok = true;

static void run(const char *name, char *block, int bne_first) {
	for (int i = 0; i < 4; ++i)
		result[i] = 0;
	((void (*)(uintptr_t, volatile uint32_t *, int))block)((uintptr_t)ld_data - 510, result, bne_first);
	tb_printf("ld with base register %s, %s\n", name, bne_first ? "after the bne at 0x102" : "entered at 0x0fc");
	tb_printf("a0     = %08x\n", result[1]);
	tb_printf("a1     = %08x\n", result[2]);
	int32_t auipc_offs = (int32_t)(result[0] - (uintptr_t)block);
	tb_printf("auipc  = block + 0x%x\n", auipc_offs);
	all_ok = all_ok && result[1] == 0xaaaa0001u && result[2] == 0xbbbb0002u &&
		auipc_offs == 0x108 && result[3] == 0;
}

int main() {
	run("t2", ppb_block_t2, 0);
	run("t2", ppb_block_t2, 1);
	run("t1", ppb_block_t1, 0);
	run("t1", ppb_block_t1, 1);
	tb_assert(all_ok, "ld and auipc should give the same results as when entered at 0x0fc\n");
	return 0;
}
