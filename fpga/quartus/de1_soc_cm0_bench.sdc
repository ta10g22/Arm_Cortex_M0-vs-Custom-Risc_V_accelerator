# ============================================================
# Synopsys Design Constraints - DE1-SoC Cortex-M0 Scaffold
# ============================================================
# Target clock: 50 MHz
# ============================================================

create_clock -name clk_50mhz -period 20.000 [get_ports clk_50mhz]

derive_pll_clocks
derive_clock_uncertainty

# Conservative board-level I/O assumptions for bring-up
set_input_delay -clock clk_50mhz -max 5.0 [get_ports {sw[*]}]
set_input_delay -clock clk_50mhz -min 0.0 [get_ports {sw[*]}]
set_input_delay -clock clk_50mhz -max 5.0 [get_ports {key[*]}]
set_input_delay -clock clk_50mhz -min 0.0 [get_ports {key[*]}]
set_input_delay -clock clk_50mhz -max 5.0 [get_ports n_reset]
set_input_delay -clock clk_50mhz -min 0.0 [get_ports n_reset]
set_input_delay -clock clk_50mhz -max 5.0 [get_ports uart_rx]
set_input_delay -clock clk_50mhz -min 0.0 [get_ports uart_rx]

set_output_delay -clock clk_50mhz -max 5.0 [get_ports {led[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {led[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex0[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex0[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex1[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex1[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex2[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex2[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex3[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex3[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex4[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex4[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports {hex5[*]}]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports {hex5[*]}]
set_output_delay -clock clk_50mhz -max 5.0 [get_ports uart_tx]
set_output_delay -clock clk_50mhz -min 0.0 [get_ports uart_tx]

set_false_path -from [get_ports n_reset]
set_false_path -from [get_ports {sw[*]}]
set_false_path -from [get_ports {key[*]}]
set_false_path -to [get_ports {led[*]}]
set_false_path -to [get_ports {hex0[*]}]
set_false_path -to [get_ports {hex1[*]}]
set_false_path -to [get_ports {hex2[*]}]
set_false_path -to [get_ports {hex3[*]}]
set_false_path -to [get_ports {hex4[*]}]
set_false_path -to [get_ports {hex5[*]}]
