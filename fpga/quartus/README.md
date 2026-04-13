# DE1-SoC Quartus Scaffold for Cortex-M0 Benchmark

This folder mirrors the layout used in the RISC-V project so the board bring-up work stays familiar:

```text
fpga/
├── quartus/
│   ├── de1_soc_cm0_bench.qpf
│   ├── de1_soc_cm0_bench.qsf
│   ├── de1_soc_cm0_bench.sdc
│   ├── firmware.mif
│   ├── firmware0.mif
│   ├── firmware1.mif
│   ├── firmware2.mif
│   └── firmware3.mif
└── rtl/
    └── soc_top.sv
```

## Current Scope

This is now a **real DE1-SoC Cortex-M0 wrapper**, but still an unvalidated first hardware port.

What is already prepared:

- DE1-SoC device selection: `5CSEMA5F31C6`
- board clock and reset pins
- LED, switch, key, and HEX display pin assignments
- UART pins on `GPIO_0[0]` and `GPIO_0[1]`, matching the previous RISC-V setup
- a DE1-SoC `soc_top.sv` that instantiates `cmsdk_mcu_system`
- AHB ROM and RAM wrappers for the Cortex-M0 memory map
- a firmware image flow from `sw/bench` into Quartus ROM init files

What is **not** done yet:

- Quartus validation on a real machine
- timing/resource cleanup after first compile
- any fixes that may be needed if the vendor RTL expects additional search paths or synthesis-specific options

## UART Wiring

Use the same external USB-to-TTL wiring as before:

- `uart_tx` -> `GPIO_0[0]` -> `PIN_AC18`
- `uart_rx` -> `GPIO_0[1]` -> `PIN_Y17`
- common GND
- 3.3V TTL levels only
- terminal settings: `115200`, `8-N-1`, no flow control

## Firmware Files

The hardware wrapper now expects a Quartus ROM init file called:

- `firmware.mif`

Generate and install the firmware images with:

```sh
make -C sw/bench install-images
```

That target copies these files into `fpga/quartus/`:

- `firmware.mif` for the Quartus-initialized boot ROM used by `soc_top.sv`
- `firmware0.mif` to `firmware3.mif`
- `firmware_rom.hex` as an auxiliary image artifact from the firmware build

## Intended Next Step

Open `de1_soc_cm0_bench.qpf` in Quartus on the university machine, compile it, and then fix whatever the first synthesis or fitter issues actually are on real tools.
