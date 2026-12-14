# hazard3-repro

Reproducers for bug reports against [Hazard3](https://github.com/Wren6991/Hazard3). One directory per report:

* `breakpoint-on-amo/`: an execute breakpoint on an AMO hangs the core
* `fence-i-pmp-execute/`: U-mode PMP execute permission is not enforced on instructions fetched sequentially after `fence.i`
* `zilsd-x0/`: Zilsd `ld` with rd = x0 writes x1, and `sd` with rs2 = x0 stores x1 as the upper word
* `step-break-csr-write/`: a single-step (icount trigger) break on a CSR-writing instruction does not inhibit the CSR write
* `step-after-refetch/`: single-step (icount trigger) does not break after `fence.i` or a `pmpaddr` write
* `rve-csr-imm/`: RV32E: `csrrwi`/`csrrsi`/`csrrci` with an immediate of 16 to 31 raise an illegal-instruction exception
* `zilsd-partial-predict/`: branch predictor + Zilsd: partial-predicted-branch recovery on an `ld` lands 4 bytes off
* `mte-umode/`: with `tcontrol.mte` = 0, action-0 triggers set for U-mode do not fire in U-mode

Each directory holds the test source in the format of Hazard3's `test/sim/sw_testcases`, the prebuilt ELF (symbols kept), the flat binary, the disassembly, and the test's output on `stable` (8af9929, v1.1.1) and `develop` (ba0c83c) with `tb_cxxrtl` in its default configuration (`rve-csr-imm/`: `CONFIG=default_rve`). The commands are in each report.
