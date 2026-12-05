# hazard3-repro

Reproducers for bug reports against [Hazard3](https://github.com/Wren6991/Hazard3). One directory per report:

* `breakpoint-on-amo/`: an execute breakpoint on an AMO hangs the core
* `fence-i-pmp-execute/`: U-mode PMP execute permission is not enforced on instructions fetched sequentially after `fence.i`
* `zilsd-x0/`: Zilsd `ld` with rd = x0 writes x1, and `sd` with rs2 = x0 stores x1 as the upper word

Each directory holds the test source in the format of Hazard3's `test/sim/sw_testcases`, the prebuilt ELF (symbols kept), the flat binary, the disassembly, and the test's output on `stable` (8af9929, v1.1.1) and `develop` (ba0c83c) with `tb_cxxrtl` in its default configuration. The commands are in each report.
