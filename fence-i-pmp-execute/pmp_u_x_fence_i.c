#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"
#include "pmp.h"

// U-mode has X permission on one 16-byte PMP region only, and runs off the
// end of that region into memory where it has no permissions. This should
// raise an instruction access fault at the first address past the region,
// whichever instructions were executed inside the region.

/*EXPECTED-OUTPUT***************************************************************

Run off end of X region after nops
mcause = 1
mepc   = region end + 0
a0     = 0
Run off end of X region after fence.i
mcause = 1
mepc   = region end + 0
a0     = 0

*******************************************************************************/

#define MCAUSE_INSTR_FAULT 1
#define MCAUSE_ECALL_UMODE 8

#define REGION_SIZE 16

// The first 16 bytes of each function are covered by the X region. The code
// after that must not execute in U-mode: it counts in a0 how many
// instructions ran past the end of the region, then does an ecall.

void __attribute__((naked, noinline, aligned(16))) nops_then_overrun(void) {
	asm (
	".option push\n"
	".option norvc\n"
		"nop\n"
		"nop\n"
		"nop\n"
		"nop\n"
		// --- end of U-mode X region ---
		"addi a0, a0, 1\n"
		"addi a0, a0, 1\n"
		"addi a0, a0, 1\n"
		"ecall\n"
	".option pop\n"
	);
}

void __attribute__((naked, noinline, aligned(16))) fence_i_then_overrun(void) {
	asm (
	".option push\n"
	".option norvc\n"
		"nop\n"
		"fence.i\n"
		"nop\n"
		"nop\n"
		// --- end of U-mode X region ---
		"addi a0, a0, 1\n"
		"addi a0, a0, 1\n"
		"addi a0, a0, 1\n"
		"ecall\n"
	".option pop\n"
	);
}

// Enter f in U-mode with a0 = 0. The U-mode code is expected to trap; the
// trap lands on the local label. Returns the value of a0 at the trap.
static uint32_t __attribute__((noinline)) run_umode(void (*f)(void)) {
	uint32_t a0_at_trap;
	clear_csr(mstatus, 0x1800u);
	write_csr(mepc, f);
	asm volatile (
		"la s0, 1f\n"
		"csrrw s0, mtvec, s0\n"
		"li a0, 0\n"
		"mret\n"
		".p2align 2\n"
		"1:\n"
		"csrw mtvec, s0\n"
		"mv %0, a0\n"
		: "=r" (a0_at_trap)
		:
		: "s0", "a0"
	);
	return a0_at_trap;
}

static void test(const char *name, void (*f)(void)) {
	tb_printf("Run off end of X region after %s\n", name);

	// One NAPOT region of 16 bytes, X only. All other regions are off, so
	// U-mode has no permissions anywhere else.
	write_pmpaddr(0, ((uintptr_t)f >> 2) | (REGION_SIZE / 8 - 1));
	write_pmpcfg(0, PMPCFG_A_NAPOT << PMPCFG_A_LSB | PMPCFG_X_BITS);

	uint32_t a0 = run_umode(f);
	uint32_t mcause = read_csr(mcause);
	uintptr_t mepc = read_csr(mepc);
	write_pmpcfg(0, 0);

	tb_printf("mcause = %u\n", mcause);
	tb_printf("mepc   = region end + %u\n", mepc - ((uintptr_t)f + REGION_SIZE));
	tb_printf("a0     = %u\n", a0);
	tb_assert(mcause == MCAUSE_INSTR_FAULT, "should be instruction access fault\n");
	tb_assert(mepc == (uintptr_t)f + REGION_SIZE, "mepc should be first address past the region\n");
	tb_assert(a0 == 0, "no instruction past the region should execute\n");
}

int main() {
	test("nops", nops_then_overrun);
	test("fence.i", fence_i_then_overrun);
	return 0;
}
