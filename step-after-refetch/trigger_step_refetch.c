#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"

#define TCONTROL_MTE  0x08
#define ICOUNT_M      (1u << 9)

// Test intent: single-step (icount trigger, M-mode, action 0) over one
// instruction. The trigger should fire after the stepped instruction
// executes, with mepc pointing at the next instruction, whatever the stepped
// instruction is. Here the stepped instruction is a nop (control), a
// fence.i, or a write to pmpaddr0 (writing back its own value).
//
// The trap vector is pointed at the end of each fragment, so a missed break
// falls through to the same place with mcause still 0.

/*EXPECTED-OUTPUT***************************************************************

Step over nop
mcause = 3
mepc   = next instruction
Step over fence.i
mcause = 3
mepc   = next instruction
Step over pmpaddr0 write
mcause = 3
mepc   = next instruction

*******************************************************************************/

static bool select_icount_trigger(void) {
	for (uint32_t tselect = 0; ; ++tselect) {
		write_csr(tselect, tselect);
		if (read_csr(tselect) != tselect)
			return false;
		uint32_t tinfo = read_csr(tinfo);
		if (tinfo & (1u << 0))
			return false;
		if (tinfo & (1u << 3))
			return true;
	}
}

#define STEP_OVER(after_label, stepped_instr) \
	asm volatile ( \
		".option push\n" \
		".option norvc\n" \
		"csrw mcause, zero\n" \
		"csrw mepc, zero\n" \
		"la t0, 1f\n" \
		"csrrw t1, mtvec, t0\n" \
		"csrr t2, pmpaddr0\n" \
		"csrw tdata1, %0\n" \
		"csrsi tcontrol, %1\n" \
		/* This instruction executes under the step */ \
		stepped_instr "\n" \
	".global " after_label "\n" \
	after_label ":\n" \
		/* The step break should be taken here */ \
		"nop\n" \
		"nop\n" \
		".option pop\n" \
	".p2align 2\n" \
	"1:\n" \
		"csrw tcontrol, zero\n" \
		"csrw tdata1, zero\n" \
		"csrw mtvec, t1\n" \
		: \
		: "r" (ICOUNT_M), "i" (TCONTROL_MTE) \
		: "t0", "t1", "t2", "memory" \
	)

static bool all_ok = true;

static void report(const char *name, uintptr_t expected_mepc) {
	uint32_t mcause = read_csr(mcause);
	uintptr_t mepc = read_csr(mepc);
	tb_printf("Step over %s\n", name);
	tb_printf("mcause = %u\n", mcause);
	tb_puts(mepc == expected_mepc ? "mepc   = next instruction\n" : "mepc   = other\n");
	all_ok = all_ok && mcause == 3 && mepc == expected_mepc;
}

int main() {
	tb_assert(select_icount_trigger(), "Failed to find an icount trigger\n");
	extern char after_nop[], after_fence_i[], after_pmpaddr[];

	STEP_OVER("after_nop", "nop");
	report("nop", (uintptr_t)after_nop);

	STEP_OVER("after_fence_i", "fence.i");
	report("fence.i", (uintptr_t)after_fence_i);

	STEP_OVER("after_pmpaddr", "csrw pmpaddr0, t2");
	report("pmpaddr0 write", (uintptr_t)after_pmpaddr);

	tb_assert(all_ok, "each step should break with mepc after the stepped instruction\n");
	return 0;
}
