module quartus_ahb_rom #(
    parameter int AW = 16,
    parameter string INIT_FILE = "firmware.mif"
) (
    input  logic          HCLK,
    input  logic          HRESETn,
    input  logic          HSEL,
    input  logic [AW-1:0] HADDR,
    input  logic [1:0]    HTRANS,
    input  logic [2:0]    HSIZE,
    input  logic          HWRITE,
    input  logic [31:0]   HWDATA,
    input  logic          HREADY,
    output logic          HREADYOUT,
    output logic [31:0]   HRDATA,
    output logic          HRESP
);

    logic [AW-3:0] sram_addr;
    logic [31:0]   sram_wdata_unused;
    logic [31:0]   sram_rdata;
    logic [3:0]    sram_wen_unused;
    logic          sram_cs;

    cmsdk_ahb_to_sram #(
        .AW(AW)
    ) u_ahb_to_sram (
        .HCLK(HCLK),
        .HRESETn(HRESETn),
        .HSEL(HSEL),
        .HREADY(HREADY),
        .HTRANS(HTRANS),
        .HSIZE(HSIZE),
        .HWRITE(HWRITE),
        .HADDR(HADDR),
        .HWDATA(HWDATA),
        .HREADYOUT(HREADYOUT),
        .HRESP(HRESP),
        .HRDATA(HRDATA),
        .SRAMRDATA(sram_rdata),
        .SRAMADDR(sram_addr),
        .SRAMWEN(sram_wen_unused),
        .SRAMWDATA(sram_wdata_unused),
        .SRAMCS(sram_cs)
    );

    // Quartus-native ROM inference with explicit MIF preload.
    altsyncram #(
        .operation_mode("ROM"),
        .width_a(32),
        .widthad_a(AW - 2),
        .numwords_a(1 << (AW - 2)),
        .outdata_reg_a("UNREGISTERED"),
        .init_file(INIT_FILE),
        .lpm_type("altsyncram"),
        .intended_device_family("Cyclone V"),
        .power_up_uninitialized("FALSE")
    ) u_rom (
        .clock0(HCLK),
        .clocken0(1'b1),
        .address_a(sram_addr),
        .q_a(sram_rdata),
        .aclr0(1'b0),
        .rden_a(sram_cs),
        .data_a(32'h0000_0000),
        .wren_a(1'b0),
        .byteena_a(1'b1),
        .addressstall_a(1'b0)
    );

endmodule
