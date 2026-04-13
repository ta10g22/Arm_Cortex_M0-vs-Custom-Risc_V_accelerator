`timescale 1ns / 1ps

module soc_top (
    input  logic       clk_50mhz,
    input  logic       n_reset,
    output logic [9:0] led,
    input  logic [9:0] sw,
    input  logic [3:1] key,
    output logic [6:0] hex0,
    output logic [6:0] hex1,
    output logic [6:0] hex2,
    output logic [6:0] hex3,
    output logic [6:0] hex4,
    output logic [6:0] hex5,
    output logic       uart_tx,
    input  logic       uart_rx
);

    localparam int ROM_AW = 16;
    localparam int RAM_AW = 16;

    logic [2:0] reset_sync;
    logic       fpga_reset_n;
    logic       fpga_npor;

    logic       hresetn;
    logic       presetn;
    logic       cpu0_hresetn;
    logic       poresetn;

    logic       sys_reset_req;
    logic       wdog_reset_req;
    logic       lockup;
    logic       lockupreset;
    logic       reg_cdbgpwrup_ack;
    logic       cdbgpwrup_req;

    logic [31:0] HADDR;
    logic [1:0]  HTRANS;
    logic [2:0]  HSIZE;
    logic        HWRITE;
    logic [31:0] HWDATA;
    logic        HREADY;

    logic        flash_hsel;
    logic        flash_hreadyout;
    logic [31:0] flash_hrdata;
    logic        flash_hresp;

    logic        sram_hsel;
    logic        sram_hreadyout;
    logic [31:0] sram_hrdata;
    logic        sram_hresp;

    logic        boot_hsel;

    logic        apbactive;
    logic        sleeping_unused;
    logic        sleepdeep_unused;
    logic        pmuenable_unused;
    logic        gatehclk_unused;
    logic        wakeup_unused;
    logic        wicenack_unused;
    logic        sleepholdack_unused;

    logic        p0_uart_in_unused;
    logic [15:0] p0_in;
    logic [15:0] p0_out;
    logic [15:0] p0_outen;
    logic [15:0] p0_altfunc;
    logic [15:0] p1_in;
    logic [15:0] p1_out;
    logic [15:0] p1_outen;
    logic [15:0] p1_altfunc;

    logic        uart0_txd;
    logic        uart0_txen_unused;

    logic        dbg_swdo_unused;
    logic        dbg_swdoen_unused;
    logic        dbg_tdo_unused;
    logic        dbg_ntdoen_unused;

    logic [25:0] clkdiv_100hz;
    logic        clk_100hz;

    function automatic [6:0] hex_decode(input logic [3:0] val);
        case (val)
            4'h0: hex_decode = 7'b1000000;
            4'h1: hex_decode = 7'b1111001;
            4'h2: hex_decode = 7'b0100100;
            4'h3: hex_decode = 7'b0110000;
            4'h4: hex_decode = 7'b0011001;
            4'h5: hex_decode = 7'b0010010;
            4'h6: hex_decode = 7'b0000010;
            4'h7: hex_decode = 7'b1111000;
            4'h8: hex_decode = 7'b0000000;
            4'h9: hex_decode = 7'b0010000;
            4'hA: hex_decode = 7'b0001000;
            4'hB: hex_decode = 7'b0000011;
            4'hC: hex_decode = 7'b1000110;
            4'hD: hex_decode = 7'b0100001;
            4'hE: hex_decode = 7'b0000110;
            4'hF: hex_decode = 7'b0001110;
            default: hex_decode = 7'b1111111;
        endcase
    endfunction

    always_ff @(posedge clk_50mhz or negedge n_reset) begin
        if (!n_reset) begin
            reset_sync <= 3'b000;
        end else begin
            reset_sync <= {reset_sync[1:0], 1'b1};
        end
    end

    assign fpga_reset_n = reset_sync[2];
    assign fpga_npor = fpga_reset_n;

    always_ff @(posedge clk_50mhz or negedge fpga_npor) begin
        if (!fpga_npor) begin
            hresetn <= 1'b0;
            presetn <= 1'b0;
        end else if (sys_reset_req || wdog_reset_req || (lockup && lockupreset)) begin
            hresetn <= 1'b0;
            presetn <= 1'b0;
        end else begin
            hresetn <= 1'b1;
            presetn <= 1'b1;
        end
    end

    always_ff @(posedge clk_50mhz or negedge fpga_reset_n) begin
        if (!fpga_reset_n) begin
            cpu0_hresetn <= 1'b0;
        end else if (sys_reset_req || wdog_reset_req || (lockup && lockupreset)) begin
            cpu0_hresetn <= 1'b0;
        end else begin
            cpu0_hresetn <= 1'b1;
        end
    end

    assign poresetn = fpga_reset_n;

    always_ff @(posedge clk_50mhz or negedge fpga_reset_n) begin
        if (!fpga_reset_n) begin
            reg_cdbgpwrup_ack <= 1'b0;
        end else begin
            reg_cdbgpwrup_ack <= cdbgpwrup_req;
        end
    end

    always_ff @(posedge clk_50mhz or negedge fpga_reset_n) begin
        if (!fpga_reset_n) begin
            clkdiv_100hz <= '0;
        end else begin
            if (clkdiv_100hz == 26'd249999) begin
                clkdiv_100hz <= '0;
            end else begin
                clkdiv_100hz <= clkdiv_100hz + 26'd1;
            end
        end
    end

    assign clk_100hz = (clkdiv_100hz < 26'd125000);

    assign p0_in = 16'h0000;
    assign p1_in = {3'b000, key[3:1], sw[9:0]};

    always_comb begin
        led = 10'h000;
        for (int i = 0; i < 10; i++) begin
            if (p0_outen[i] && !p0_altfunc[i]) begin
                led[i] = p0_out[i];
            end
        end

        hex0 = hex_decode(p0_out[3:0]);
        hex1 = hex_decode(p0_out[7:4]);
        hex2 = hex_decode(p0_out[11:8]);
        hex3 = hex_decode(p0_out[15:12]);
        hex4 = hex_decode(p1_out[3:0]);
        hex5 = hex_decode(p1_out[7:4]);
    end

    assign uart_tx = uart0_txd;
    assign p0_uart_in_unused = uart_rx;

    cmsdk_mcu_system #(
        .BASEADDR_GPIO0(32'h4001_0000),
        .BASEADDR_GPIO1(32'h4001_1000),
        .BE(0),
        .BKPT(4),
        .DBG(1),
        .NUMIRQ(32),
        .SMUL(0),
        .SYST(1),
        .WIC(0),
        .WICLINES(34),
        .WPT(2),
        .CLKGATE_PRESENT(0),
        .BOOT_MEM_TYPE(0),
        .INCLUDE_DMA(0),
        .DMA_CHANNEL_NUM(0),
        .INCLUDE_BITBAND(0),
        .INCLUDE_JTAG(0)
    ) u_cmsdk_mcu_system (
        .FCLK(clk_50mhz),
        .HCLK(clk_50mhz),
        .DCLK(clk_50mhz),
        .SCLK(clk_50mhz),
        .HRESETn(cpu0_hresetn),
        .PORESETn(poresetn),
        .DBGRESETn(fpga_reset_n),
        .RSTBYPASS(1'b0),
        .PCLK(clk_50mhz),
        .PCLKG(clk_50mhz),
        .SLOWCLK(clk_50mhz),
        .SLOWCLKG(clk_50mhz),
        .PRESETn(presetn),
        .PCLKEN(1'b1),
        .zbt_boot_ctrl(1'b0),

        .HADDR(HADDR),
        .HTRANS(HTRANS),
        .HSIZE(HSIZE),
        .HWRITE(HWRITE),
        .HWDATA(HWDATA),
        .HREADY(HREADY),

        .flash_hsel(flash_hsel),
        .flash_hreadyout(flash_hreadyout),
        .flash_hrdata(flash_hrdata),
        .flash_hresp(flash_hresp),

        .sram_hsel(sram_hsel),
        .sram_hreadyout(sram_hreadyout),
        .sram_hrdata(sram_hrdata),
        .sram_hresp(sram_hresp),

        .boot_hsel(boot_hsel),
        .boot_hreadyout(1'b1),
        .boot_hrdata(32'h0000_0000),
        .boot_hresp(1'b0),

        .APBACTIVE(apbactive),
        .SLEEPING(sleeping_unused),
        .SLEEPDEEP(sleepdeep_unused),
        .SYSRESETREQ(sys_reset_req),
        .WDOGRESETREQ(wdog_reset_req),
        .LOCKUP(lockup),
        .LOCKUPRESET(lockupreset),
        .PMUENABLE(pmuenable_unused),

        .GATEHCLK(gatehclk_unused),
        .WAKEUP(wakeup_unused),
        .WICENREQ(1'b0),
        .WICENACK(wicenack_unused),
        .CDBGPWRUPREQ(cdbgpwrup_req),
        .CDBGPWRUPACK(reg_cdbgpwrup_ack),
        .SLEEPHOLDREQn(1'b1),
        .SLEEPHOLDACKn(sleepholdack_unused),

        .uart0_rxd(uart_rx),
        .uart0_txd(uart0_txd),
        .uart0_txen(uart0_txen_unused),
        .uart1_rxd(1'b1),
        .uart1_txd(),
        .uart1_txen(),
        .uart2_rxd(1'b1),
        .uart2_txd(),
        .uart2_txen(),
        .uart3_rxd(1'b1),
        .uart3_txd(),
        .uart3_txen(),
        .uart4_rxd(1'b1),
        .uart4_txd(),
        .uart4_txen(),

        .timer0_extin(1'b0),
        .timer1_extin(1'b0),

        .p0_in(p0_in),
        .p0_out(p0_out),
        .p0_outen(p0_outen),
        .p0_altfunc(p0_altfunc),
        .p1_in(p1_in),
        .p1_out(p1_out),
        .p1_outen(p1_outen),
        .p1_altfunc(p1_altfunc),

        .spi_interrupt(1'b0),
        .i2s_interrupt(1'b0),
        .eth_interrupt(1'b0),
        .ts_interrupt(1'b0),
        .gpio2_interrupt(1'b0),
        .gpio3_interrupt(1'b0),

        .nTRST(1'b1),
        .SWCLKTCK(1'b0),
        .SWDITMS(1'b0),
        .TDI(1'b0),
        .SWDO(dbg_swdo_unused),
        .SWDOEN(dbg_swdoen_unused),
        .TDO(dbg_tdo_unused),
        .nTDOEN(dbg_ntdoen_unused),

        .DBGRESTART(1'b0),
        .DBGRESTARTED(),
        .EDBGRQ(1'b0),
        .DFTSE(1'b0)
    );

    quartus_ahb_rom #(
        .AW(ROM_AW),
        .INIT_FILE("firmware.mif")
    ) u_flash_rom (
        .HCLK(clk_50mhz),
        .HRESETn(hresetn),
        .HSEL(flash_hsel),
        .HADDR(HADDR[ROM_AW - 1:0]),
        .HTRANS(HTRANS),
        .HSIZE(HSIZE),
        .HWRITE(HWRITE),
        .HWDATA(HWDATA),
        .HREADY(HREADY),
        .HREADYOUT(flash_hreadyout),
        .HRDATA(flash_hrdata),
        .HRESP(flash_hresp)
    );

    cmsdk_ahb_ram #(
        .MEM_TYPE(2),
        .AW(RAM_AW),
        .filename(""),
        .WS_N(0),
        .WS_S(0)
    ) u_sram (
        .HCLK(clk_50mhz),
        .HRESETn(hresetn),
        .HSEL(sram_hsel),
        .HADDR(HADDR[RAM_AW - 1:0]),
        .HTRANS(HTRANS),
        .HSIZE(HSIZE),
        .HWRITE(HWRITE),
        .HWDATA(HWDATA),
        .HREADY(HREADY),
        .HREADYOUT(sram_hreadyout),
        .HRDATA(sram_hrdata),
        .HRESP(sram_hresp)
    );

endmodule
