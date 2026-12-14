#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"

#define TCONTROL_MPTE 0x80
#define TCONTROL_MTE  0x08
#define ICOUNT_M      (1u << 9)

// Test intent: an instruction-count (icount) trigger break that lands on a
// CSR-writing instruction should not let that instruction write its CSR,
// in the same way as trigger_break_csr_write.c checks for an execute
// breakpoint.
//
// icount.m is armed, then tcontrol.mte is set. One instruction (a nop)
// executes under the step, and the trigger should then break with mepc
// pointing at the next instruction, which is a CSR write. The handler
// returns to it with triggers disabled, so it then executes once.

/*EXPECTED-OUTPUT***************************************************************

Enabling single-step
In breakpoint: mscratch = 0
After breakpoint: mscratch = 1

*******************************************************************************/

volatile uint32_t mscratch_in_handler;

void __attribute__((interrupt)) handle_exception() {
	// Ensure triggers remain disabled when we return
	clear_csr(tcontrol, TCONTROL_MPTE);
	mscratch_in_handler = read_csr(mscratch);
	tb_printf("In breakpoint: mscratch = %d\n", mscratch_in_handler);
}

static bool select_icount_trigger(void) {
	// Find the trigger which supports type = 3 (icount), as in
	// trigger_step_m_u.c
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

int main() {
	tb_assert(select_icount_trigger(), "Failed to find an icount trigger\n");
	extern char csr_write_instr;
	uintptr_t addr = (uintptr_t)&csr_write_instr;
	write_csr(mscratch, 0);
	write_csr(mcause, 0);
	write_csr(mepc, 0);
	mscratch_in_handler = -1u;
	tb_printf("Enabling single-step\n");
	asm volatile (
		".option push\n"
		".option norvc\n"
		"csrw tdata1, %0\n"
		"csrsi tcontrol, %1\n"
		// This instruction executes under the step
		"nop\n"
	".global csr_write_instr\n"
	"csr_write_instr:\n"
		// The step break should be taken here, before this executes
		"csrwi mscratch, 1\n"
		".option pop\n"
		:
		: "r" (ICOUNT_M), "i" (TCONTROL_MTE)
		: "memory"
	);
	tb_printf("After breakpoint: mscratch = %d\n", read_csr(mscratch));
	tb_assert(read_csr(mepc) == addr, "bad mepc\n");
	tb_assert(read_csr(mcause) == 3, "bad mcause\n");
	tb_assert(mscratch_in_handler == 0, "CSR write under the step break should be inhibited\n");
	return 0;
}
