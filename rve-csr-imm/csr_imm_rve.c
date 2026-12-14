#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"

// Test intent: on RV32E, the CSR immediate instructions (csrrwi, csrrsi,
// csrrci) accept the full 5-bit unsigned immediate, 0 to 31. Their rs1 field
// holds the immediate, not a register number, so the RV32E restriction to
// x0-x15 does not apply to it.
//
// Run with --march=rv32emac_zicsr_zifencei on the default_rve testbench.
// Each instruction runs with mtvec pointed just after it, so an exception
// shows as mcause != 0 and the CSR unchanged.

/*EXPECTED-OUTPUT***************************************************************

csrrwi mscratch, 15
mcause   = 0
mscratch = 0000000f
csrrwi mscratch, 16
mcause   = 0
mscratch = 00000010
csrrsi mscratch, 16
mcause   = 0
mscratch = 00000011
csrrci mscratch, 31
mcause   = 0
mscratch = ffffffe0

*******************************************************************************/

#define RUN_CSR_IMM(instr) \
	asm volatile ( \
		".option push\n" \
		".option norvc\n" \
		"csrw mcause, zero\n" \
		"la t0, 1f\n" \
		"csrrw t1, mtvec, t0\n" \
		instr "\n" \
		".option pop\n" \
	".p2align 2\n" \
	"1:\n" \
		"csrw mtvec, t1\n" \
		: : : "t0", "t1", "memory" \
	)

static bool all_ok = true;

static void report(const char *name, uint32_t expected) {
	uint32_t mcause = read_csr(mcause);
	uint32_t mscratch = read_csr(mscratch);
	tb_printf("%s\n", name);
	tb_printf("mcause   = %u\n", mcause);
	tb_printf("mscratch = %08x\n", mscratch);
	all_ok = all_ok && mcause == 0 && mscratch == expected;
}

int main() {
	write_csr(mscratch, 0);
	RUN_CSR_IMM("csrrwi zero, mscratch, 15");
	report("csrrwi mscratch, 15", 15);

	write_csr(mscratch, 0);
	RUN_CSR_IMM("csrrwi zero, mscratch, 16");
	report("csrrwi mscratch, 16", 16);

	write_csr(mscratch, 1);
	RUN_CSR_IMM("csrrsi zero, mscratch, 16");
	report("csrrsi mscratch, 16", 17);

	write_csr(mscratch, 0xffffffffu);
	RUN_CSR_IMM("csrrci zero, mscratch, 31");
	report("csrrci mscratch, 31", 0xffffffe0u);

	tb_assert(all_ok, "CSR immediate instructions should accept uimm 16 to 31 on RV32E\n");
	return 0;
}
