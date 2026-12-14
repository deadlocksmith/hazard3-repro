#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"
#include "pmp.h"

// Test intent: tcontrol.mte only gates action = 0 triggers in M-mode. With
// mte = 0, an action = 0 trigger set for U-mode should still fire in U-mode.
//
// M-mode arms a U-mode trigger, then returns to U-mode with mret. mret copies
// tcontrol.mpte to tcontrol.mte, so the U-mode code runs with mte equal to
// the mpte value chosen here. Each U-mode fragment is two addi and an ecall:
// the trigger should trap with mepc at the second addi, and a missed trigger
// shows as a U-mode ecall (mcause = 8).
//
// The first case is the U-mode single-step procedure from Hazard3's
// documentation ("set icount.u before returning to U-mode via mret"),
// starting from tcontrol's reset value.

/*EXPECTED-OUTPUT***************************************************************

icount.u, tcontrol.mpte = 0
mcause = 3
mepc   = second instruction
icount.u, tcontrol.mpte = 1
mcause = 3
mepc   = second instruction
U-mode execute breakpoint, tcontrol.mpte = 0
mcause = 3
mepc   = second instruction
U-mode execute breakpoint, tcontrol.mpte = 1
mcause = 3
mepc   = second instruction

*******************************************************************************/

#define TCONTROL_MPTE    0x80

#define ICOUNT_U         (1u << 6)

#define MCONTROL_U       0x08
#define MCONTROL_EXECUTE 0x04

extern char u_second[];

void __attribute__((naked, noinline, aligned(4))) u_code(void) {
	asm (
	".option push\n"
	".option norvc\n"
		"addi a0, a0, 1\n"
	".global u_second\n"
	"u_second:\n"
		"addi a0, a0, 1\n"
		"ecall\n"
	".option pop\n"
	);
}

// Find a trigger which supports the given type (bit index in tinfo)
static uint32_t find_trigger(int type) {
	for (uint32_t tselect = 0; ; ++tselect) {
		write_csr(tselect, tselect);
		if (read_csr(tselect) != tselect)
			break;
		uint32_t tinfo = read_csr(tinfo);
		if (tinfo & (1u << 0))
			break;
		if (tinfo & (1u << type))
			return tselect;
	}
	tb_assert(false, "Failed to find trigger\n");
	return 0;
}

// Return to u_code in U-mode with tcontrol = tcontrol_val (so mte in U-mode
// equals the mpte bit given here). The U-mode code's trap lands on the local
// label.
static void __attribute__((noinline)) run_umode(uint32_t tcontrol_val) {
	clear_csr(mstatus, 0x1800u); // MPP = U
	write_csr(mepc, (uintptr_t)u_code);
	write_csr(mcause, 0);
	write_csr(tcontrol, tcontrol_val);
	asm volatile (
		"la t0, 1f\n"
		"csrrw t1, mtvec, t0\n"
		"li a0, 0\n"
		"mret\n"
	".p2align 2\n"
	"1:\n"
		"csrw mtvec, t1\n"
		:
		:
		: "t0", "t1", "a0", "memory"
	);
	write_csr(tcontrol, 0);
}

static bool all_ok = true;

static void report(void) {
	uint32_t mcause = read_csr(mcause);
	uintptr_t mepc = read_csr(mepc);
	tb_printf("mcause = %u\n", mcause);
	tb_puts(mepc == (uintptr_t)u_second ? "mepc   = second instruction\n" : "mepc   = other\n");
	all_ok = all_ok && mcause == 3 && mepc == (uintptr_t)u_second;
}

int main() {
	// Grant U-mode execute permission (only) on all addresses
	write_pmpaddr(0, -1u);
	write_pmpcfg(0, PMPCFG_A_NAPOT << PMPCFG_A_LSB | PMPCFG_X_BITS);

	uint32_t icount = find_trigger(3);
	uint32_t mcontrol = find_trigger(2);
	write_csr(tcontrol, 0);

	for (int mpte = 0; mpte <= 1; ++mpte) {
		tb_printf("icount.u, tcontrol.mpte = %d\n", mpte);
		write_csr(tselect, icount);
		write_csr(tdata1, ICOUNT_U);
		run_umode(mpte ? TCONTROL_MPTE : 0);
		write_csr(tselect, icount);
		write_csr(tdata1, 0);
		report();
	}

	for (int mpte = 0; mpte <= 1; ++mpte) {
		tb_printf("U-mode execute breakpoint, tcontrol.mpte = %d\n", mpte);
		write_csr(tselect, mcontrol);
		write_csr(tdata1, 0);
		write_csr(tdata2, (uintptr_t)u_second);
		write_csr(tdata1, MCONTROL_U | MCONTROL_EXECUTE);
		run_umode(mpte ? TCONTROL_MPTE : 0);
		write_csr(tselect, mcontrol);
		write_csr(tdata1, 0);
		report();
	}

	tb_assert(all_ok, "U-mode trigger should fire whatever tcontrol.mte\n");
	return 0;
}
