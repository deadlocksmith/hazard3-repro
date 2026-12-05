#include "tb_cxxrtl_io.h"
#include "hazard3_csr.h"
#include "zilsd_macros.h"

// Zilsd, "Use of x0 as operand":
//
// - An ld with destination x0 discards the whole 64-bit result. In
//   particular it must not write x1 (ra), the upper half of the (x0, x1)
//   pair.
//
// - An sd with source x0 stores 64 zero bits. In particular it must not
//   store x1 (ra) as the upper word.

/*EXPECTED-OUTPUT***************************************************************

ld a0 (sanity check)
lo = aaaa0001
hi = bbbb0002
ld x0
ra = 12345678
sd x0
lo = 00000000
hi = 00000000

*******************************************************************************/

static const uint32_t ld_mem[2] = {0xaaaa0001u, 0xbbbb0002u};
static volatile uint32_t sd_mem[2];

// Sanity check: an ordinary ld into the (a0, a1) pair.
static uint64_t __attribute__((naked, noinline)) ld_a0(const uint32_t *addr) {
	asm (
		"zilsd.ld x_a0, x_a0, 0\n"
		"ret\n"
	);
}

// Set ra to ra_before, execute "ld x0, 0(addr)", and return the value of ra
// afterwards. The real return address is kept in t0 meanwhile.
static uint32_t __attribute__((naked, noinline)) ld_x0(const uint32_t *addr, uint32_t ra_before) {
	asm (
		"mv t0, ra\n"
		"mv ra, a1\n"
		"zilsd.ld 0, x_a0, 0\n"
		"mv a0, ra\n"
		"jr t0\n"
	);
}

// Set ra to ra_value, then execute "sd x0, 0(addr)".
static void __attribute__((naked, noinline)) sd_x0(volatile uint32_t *addr, uint32_t ra_value) {
	asm (
		"mv t0, ra\n"
		"mv ra, a1\n"
		"zilsd.sd 0, x_a0, 0\n"
		"jr t0\n"
	);
}

int main() {
	tb_puts("ld a0 (sanity check)\n");
	uint64_t pair = ld_a0(ld_mem);
	tb_printf("lo = %08x\n", (uint32_t)pair);
	tb_printf("hi = %08x\n", (uint32_t)(pair >> 32));
	tb_assert(pair == 0xbbbb0002aaaa0001ull, "bad ld result\n");

	tb_puts("ld x0\n");
	uint32_t ra_after = ld_x0(ld_mem, 0x12345678u);
	tb_printf("ra = %08x\n", ra_after);

	tb_puts("sd x0\n");
	sd_mem[0] = 0x11111111u;
	sd_mem[1] = 0x22222222u;
	sd_x0(sd_mem, 0xdeadbeefu);
	tb_printf("lo = %08x\n", sd_mem[0]);
	tb_printf("hi = %08x\n", sd_mem[1]);

	tb_assert(ra_after == 0x12345678u, "ld x0 must not write x1\n");
	tb_assert(sd_mem[0] == 0 && sd_mem[1] == 0, "sd x0 must store zero\n");

	return 0;
}
