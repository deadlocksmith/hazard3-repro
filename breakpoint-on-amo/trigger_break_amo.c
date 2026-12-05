#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"

// M-mode installs an execute breakpoint (mcontrol, action = 0) on an
// instruction of the A extension. The breakpoint should be taken with mepc
// pointing at that instruction, and the instruction should not execute.
//
// Each fragment below ends in an ecall, so a missed breakpoint shows as
// mcause = 11. A timer interrupt is also armed as a watchdog while a fragment
// runs, so a fragment which gets stuck but can still be interrupted shows as
// mcause = 2147483655 (0x80000007).

/*EXPECTED-OUTPUT***************************************************************

No breakpoint
mcause = 11
word   = 11111112
Breakpoint on lr.w
mcause = 3
mepc   = breakpoint address
word   = 11111111
Breakpoint on amoadd.w
mcause = 3
mepc   = breakpoint address
word   = 11111111

*******************************************************************************/

#define TCONTROL_MPTE     0x80

#define MCONTROL_M        0x40
#define MCONTROL_EXECUTE  0x04

#define MCAUSE_BREAKPOINT 3
#define MCAUSE_ECALL_M    11

#define WATCHDOG_CYCLES   3000

volatile uint32_t word;

extern char the_lr[], the_amo[];

// On entry to each fragment: a0 = &word, a1 = 1.

void __attribute__((naked, noinline, aligned(4))) frag_lr(void) {
	asm (
	".option push\n"
	".option norvc\n"
		"nop\n"
	".global the_lr\n"
	"the_lr:\n"
		"lr.w a2, (a0)\n"
		"ecall\n"
	".option pop\n"
	);
}

void __attribute__((naked, noinline, aligned(4))) frag_amo(void) {
	asm (
	".option push\n"
	".option norvc\n"
		"nop\n"
	".global the_amo\n"
	"the_amo:\n"
		"amoadd.w a2, a1, (a0)\n"
		"ecall\n"
	".option pop\n"
	);
}

// Run a fragment in M-mode with interrupts enabled. The fragment's trap
// (breakpoint, ecall or watchdog) lands on the local label, and the result is
// "returned" in mcause and mepc.
static void __attribute__((noinline)) run_fragment(void (*frag)(void)) {
	mm_timer->mtime = 0;
	mm_timer->mtimeh = 0;
	mm_timer->mtimecmph = 0;
	mm_timer->mtimecmp = WATCHDOG_CYCLES;
	write_csr(mie, 0x80); // mtie
	asm volatile (
		"csrw mcause, zero\n"
		"li t0, 0x1880\n" // MPP = M, MPIE = 1
		"csrs mstatus, t0\n"
		"la t0, 1f\n"
		"csrw mtvec, t0\n"
		"csrw mepc, %0\n"
		"mv a0, %1\n"
		"li a1, 1\n"
		"mret\n"
	".p2align 2\n"
	"1:\n"
		:
		: "r" ((uintptr_t)frag), "r" ((uintptr_t)&word)
		: "t0", "a0", "a1", "a2"
	);
	write_csr(mie, 0);
}

static void clear_breakpoint(void) {
	write_csr(tcontrol, 0);
	write_csr(tselect, 0);
	write_csr(tdata1, 0);
	write_csr(tdata2, 0);
}

static void set_mmode_breakpoint(uintptr_t addr) {
	// mret copies mpte to mte, enabling the trigger in the fragment
	write_csr(tcontrol, TCONTROL_MPTE);
	write_csr(tselect, 0);
	write_csr(tdata2, addr);
	write_csr(tdata1, MCONTROL_M | MCONTROL_EXECUTE);
}

static void test_breakpoint(const char *name, void (*frag)(void), char *addr) {
	tb_printf("Breakpoint on %s\n", name);
	word = 0x11111111u;
	set_mmode_breakpoint((uintptr_t)addr);
	run_fragment(frag);
	uint32_t mcause = read_csr(mcause);
	uintptr_t mepc = read_csr(mepc);
	clear_breakpoint();
	tb_printf("mcause = %u\n", mcause);
	tb_assert(mcause == MCAUSE_BREAKPOINT, "should be breakpoint\n");
	tb_puts(mepc == (uintptr_t)addr ? "mepc   = breakpoint address\n" : "mepc   = other address\n");
	tb_assert(mepc == (uintptr_t)addr, "mepc should point to the breakpoint\n");
	tb_printf("word   = %08x\n", word);
	tb_assert(word == 0x11111111u, "instruction under breakpoint should not execute\n");
}

int main() {
	clear_breakpoint();

	tb_puts("No breakpoint\n");
	word = 0x11111111u;
	run_fragment(frag_amo);
	tb_printf("mcause = %u\n", read_csr(mcause));
	tb_assert(read_csr(mcause) == MCAUSE_ECALL_M, "should be M-mode ecall\n");
	tb_printf("word   = %08x\n", word);
	tb_assert(word == 0x11111112u, "AMO should have executed\n");

	test_breakpoint("lr.w", frag_lr, the_lr);
	test_breakpoint("amoadd.w", frag_amo, the_amo);

	return 0;
}
