# Cortex-M0 Software Baseline Benchmark

This repo is the stripped-down starting point for a Cortex-M0 software-only benchmark that will be compared against the PicoRV32 + SpMM accelerator system from the other project.

## What This Repo Contains

- `IP/arm_m0/cores`, `IP/arm_m0/logical`, `IP/arm_m0/smm_common`, `IP/arm_m0/RevC`
  Retained vendor RTL and Quartus project content needed to synthesize the Arm DesignStart platform.
- `IP/arm_m0/software/cmsis`
  CMSIS core, device headers, startup code, and linker support for Cortex-M0.
- `IP/arm_m0/software/common/retarget`
  Vendor UART retarget support.
- `IP/arm_m0/software/common/fpga_defs`
  FPGA-side register definitions, including the free-running cycle counter.
- `IP/arm_m0/software/common/scripts`
  Linker scripts used by the GCC firmware flow.
- `sw/bench`
  Minimal Cortex-M0 benchmark firmware scaffold for this repo.

Everything else from the vendor drop that was not on the Quartus synthesis path or needed for the benchmark software flow has been removed.

## Important Status

The Cortex-M0 here is a synthesizable softcore, not the hard processor system from the Cyclone V SoC.

Evidence in this repo:

- The core itself is delivered as integration-level Verilog under [CORTEXM0INTEGRATION.v](/Users/admin/Documents/GitHub/Arm_Cortex_M0-vs-Custom-Risc_V_accelerator/IP/arm_m0/cores/cortexm0_designstart_r2p0/logical/cortexm0_integration/verilog/CORTEXM0INTEGRATION.v:1).
- The retained Quartus project targets the Cyclone V family in [SMM_M0DS_AN387.qsf](/Users/admin/Documents/GitHub/Arm_Cortex_M0-vs-Custom-Risc_V_accelerator/IP/arm_m0/RevC/SMM_M0DS/synthesis/SMM_M0DS_AN387.qsf:1059).

## DE1-SoC Reality Check

This does **not** mean the current Quartus project is already a DE1-SoC design.

The retained top-level is the Arm AN387 / V2M-MPS2-style platform, not a DE1-SoC board wrapper:

- [fpga_system.v](/Users/admin/Documents/GitHub/Arm_Cortex_M0-vs-Custom-Risc_V_accelerator/IP/arm_m0/RevC/SMM_M0DS/fpga_top/verilog/fpga_system.v:23)
- [fpga_top.v](/Users/admin/Documents/GitHub/Arm_Cortex_M0-vs-Custom-Risc_V_accelerator/IP/arm_m0/RevC/SMM_M0DS/fpga_top/verilog/fpga_top.v:23)

The current Quartus project also names device `5CEBA9F31C8`, which is a Cyclone V FPGA target, but not the DE1-SoC board device/package setup. So the correct statement is:

- `Yes`: the Cortex-M0 softcore can be implemented in Cyclone V FPGA fabric.
- `Not yet`: this repo is not currently pinned out or packaged as a DE1-SoC-ready design.

To run this on the DE1-SoC board, the next hardware step is a board port:

- replace the AN387/MPS2 top-level and pin assignments
- adapt clocks and resets to DE1-SoC
- choose a memory strategy that fits the benchmark scope
- keep UART and the FPGA cycle counter path for comparable measurements

## Benchmarking Approach

The clean comparison for this repo is:

- Cortex-M0 software-only SpMM on FPGA fabric
- measured with the platform MMIO cycle counter at `FPGASYS->COUNTCYC`
- reported over UART

Current DE1-SoC wrapper UART expectation:

- `115200`, `8-N-1`, no flow control on `uart_tx`/`uart_rx`

The cycle counter register definition is already present in [v2mm1.h](/Users/admin/Documents/GitHub/Arm_Cortex_M0-vs-Custom-Risc_V_accelerator/IP/arm_m0/software/common/fpga_defs/v2mm1.h:82).

## Software Build

The benchmark scaffold lives in `sw/bench`.

Build command:

```sh
make -C sw/bench
```

Current external prerequisite:

- `arm-none-eabi-gcc` must be installed and on `PATH`

That toolchain is not installed in the current environment, so the new firmware scaffold has not been compiled in this session.

## Licensing Note

This repo still contains Arm DesignStart vendor material. Before publishing this repository publicly, check the license terms attached to your Cortex-M0 package.
