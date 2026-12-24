// NEXTDOSVAULT (0.52): the span engine through sram_arb with a simple SRAM: clocks a pixel
// for each kind of run, and the memory after them in perf_out.hex (to compare two
// versions of the engine).  iverilog -g2012 sim/tb_perf.v next/span_engine.v next/sram_arb.v

`timescale 1ns/1ps
module tb_perf;
reg clk = 0; always #5.2 clk = ~clk;
reg rst = 1;
reg wr = 0; reg [5:0] ra = 0; reg [31:0] wd = 0;
wire [31:0] status; wire full, busy;
wire e_stb, e_we, e_take, e_rv; wire [21:0] e_addr; wire [3:0] e_be; wire [31:0] e_d; wire [15:0] e_q;
wire [20:0] sa; wire [15:0] sdo, sden; reg [15:0] sdi; wire ce, oe, we, ub, lb;
span_engine sp(.clk(clk), .rst(rst), .c_wr(wr), .c_ra(ra), .c_wd(wd), .status(status), .c_full(full), .busy(busy),
  .e_stb(e_stb), .e_we(e_we), .e_addr(e_addr), .e_be(e_be), .e_d(e_d), .e_take(e_take), .e_rv(e_rv), .e_q(e_q));
sram_arb arb(.clk(clk), .reset(1'b0), .i_stb(1'b0), .i_addr(20'd0), .d_stb(1'b0), .d_burst(1'b0), .d_we(1'b0), .d_addr(20'd0), .d_be(4'd0), .d_d(32'd0),
  .h_req_t(1'b0), .h_we(1'b0), .h_addr(20'd0), .h_be(4'd0), .h_d(32'd0),
  .e_stb(e_stb), .e_we(e_we), .e_addr(e_addr), .e_be(e_be), .e_d(e_d), .e_take(e_take), .e_rv(e_rv), .e_q(e_q),
  .sram_a(sa), .sram_dout(sdo), .sram_dout_en(sden), .sram_din(sdi), .sram_ce_n(ce), .sram_oe_n(oe), .sram_we_n(we), .sram_ub_n(ub), .sram_lb_n(lb));
reg [15:0] mem [0:(1<<18)-1];
always @(sa or we) sdi = mem[sa[17:0]];
always @(posedge clk) if (!we) begin if (!lb) mem[sa[17:0]][7:0] <= sdo[7:0]; if (!ub) mem[sa[17:0]][15:8] <= sdo[15:8]; end
task reg_w(input [5:0] a, input [31:0] v); begin @(negedge clk); ra = a; wd = v; #1 while (full) @(negedge clk); wr = 1; @(negedge clk); wr = 0; end endtask
integer i, t0, t1;
localparam TX = 32'h10000, CM = 32'h20000, FB = 32'h40000, ZB = 32'h60000;
reg [31:0] stride = 0;
task runs(input [31:0] tex, input [31:0] w, input [31:0] ss, input [31:0] ts, input [31:0] cm, input [31:0] flags, input [8:0] n, input integer reps, input [255:0] name);
	integer r;
	begin
	for (i = 0; i < 65536; i = i + 1) mem[(ZB >> 1) + i] = (i * 37) & 16'h1FFF;
	reg_w(10, stride); reg_w(1, tex); reg_w(2, w); reg_w(5, ss); reg_w(6, ts); reg_w(8, cm); reg_w(13, 32'h100);
	@(negedge clk); t0 = $time;
	for (r = 0; r < reps; r = r + 1) begin
		reg_w(0, FB + r * 320); reg_w(11, ZB + r * 640); reg_w(3, 0); reg_w(4, 0); reg_w(12, 32'h10000000);
		reg_w(7, flags | n);
	end
	@(negedge clk); while (busy) @(negedge clk);
	t1 = $time;
	$display("%0s: %0d px, %0.2f clocks/px", name, n * reps, (t1 - t0) / 10.4 / (n * reps));
	end
endtask
initial begin #50000000 $display("TIMEOUT st=%0d qn=%0d", sp.st, sp.q_n); $finish; end
initial begin
	for (i = 0; i < (1 << 18); i = i + 1) mem[i] = i * 7 + 3;
	repeat (4) @(negedge clk); rst = 0;
	runs(TX, 64, 32'h10000, 32'h0, 0, 32'h60000, 64, 16, "textured, z, 1 texel/px");
	runs(TX, 64, 32'h10000, 32'h0, CM, 32'h60000, 64, 16, "textured+cmap, z, 1 texel/px");
	runs(TX, 64, 32'h04000, 32'h0, CM, 32'h60000, 64, 16, "textured+cmap, z, 4 px/texel");
	runs(TX, 0, 32'h0, 32'h0, 0, 32'h20000, 64, 16, "solid, z");
	runs(TX, 8, 32'h00800, 32'h00400, 0, 32'h20000, 64, 16, "lit table, z");
	runs(TX, 64, 32'h10000, 32'h0, 0, 32'h0, 64, 16, "textured, no z");
	runs(TX, 64, 32'h10000, 32'h0, CM, 32'h0, 64, 16, "textured+cmap, no z (Doom floor)");
	runs(TX, 64, 32'h04000, 32'h0, CM, 32'h0, 64, 16, "textured+cmap, no z, 4 px/texel");
	stride = 320;
	runs(TX, 64, 32'h10000, 32'h3000, CM, 32'h0, 64, 16, "column+cmap");
	runs(TX, 64, 32'h10000, 32'h3000, 0, 32'h0, 33, 16, "column");
	stride = 0;
	runs(TX, 64, 32'h1234, 32'h0, 0, 32'h10000, 63, 16, "depth mode");
	runs(TX, 64, 32'h9000, 32'h2100, CM, 32'h60000, 61, 16, "textured+cmap z k0 odd");
	runs(TX, 64, 32'h9000, 32'h2100, 0, 32'h20000, 7, 16, "short z");
	$writememh("perf_out.hex", mem, 32'h18000, 32'h3FFFF);
	$finish;
end
endmodule
