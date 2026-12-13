// NEXTDOSVAULT: the game's machine in simulation.  The hardware test program
// (game/hwtest, built with --sim) runs on the VexRiscv out of a model of the
// SRAM chip, which checks the pins' timing; the test bench answers its file
// requests, as fw/serve.c does, through the host port.
`timescale 1ns/1ps
module tb_game;

reg clk = 1, clk_sys = 1;
always #5.208 clk = ~clk;
always @(posedge clk) clk_sys = ~clk_sys;      // in phase, half the rate

// ---- the SRAM: 10 ns parts as fitted to the Next: address access 10 ns,
// output on 5 ns after OE, off 5 ns after it
wire [20:0] a;
wire [15:0] dout, den;
wire [15:0] dq;
wire ce_n, oe_n, we_n, ub_n, lb_n;
reg [15:0] mem [0:2097151];
genvar i;
generate for (i = 0; i < 16; i = i + 1) assign dq[i] = den[i] ? dout[i] : 1'bz; endgenerate
wire [20:0] #10 a_d = a;
wire        #5  oe_d = oe_n;
wire        #5  we_d = we_n;
reg  [15:0] q; integer wc = 0;
always @(a or a_d or wc) q = (a_d === a) ? mem[a] : 16'hxxxx;
assign dq = (!oe_d && we_d && we_n) ? q : 16'hzzzz;
time t_a = 0, t_we = 0;
integer bad_pins = 0;
always @(a) begin if (we_n === 0) begin bad_pins = bad_pins + 1; $display("%t address moved in a write", $time); end t_a = $time; end
always @(negedge we_n) begin t_we = $time; if ($time > 100 && $time - t_a < 4) begin bad_pins = bad_pins + 1; $display("%t WE too soon after the address", $time); end end
always @(posedge we_n) if ($time > 100) begin
	if ($time - t_we < 8) begin bad_pins = bad_pins + 1; $display("%t short WE", $time); end
	if (!lb_n) mem[a][7:0]  = dq[7:0];
	if (!ub_n) mem[a][15:8] = dq[15:8];
	wc = wc + 1;
	if (^dq === 1'bx && !lb_n && !ub_n && a < 21'h1FF800) begin bad_pins = bad_pins + 1; $display("%t unknown data written (not the stack) at %h", $time, a); end
end
// both drive: the chip still on while the FPGA drives
always @(posedge clk) if (den[0] && !oe_d) begin bad_pins = bad_pins + 1; $display("%t bus fight", $time); end

// ---- the machine
reg         run = 0, pause = 0;
reg         ev_wr = 0; reg [31:0] ev_d = 0;
wire        rq_t; reg rq_done_t = 0; wire [21:0] rq_addr;
wire [15:0] shown;
reg         h_req_t = 0; wire h_ack_t; reg h_we = 0; reg [19:0] h_addr = 0; reg [3:0] h_be = 0; reg [31:0] h_d = 0; wire [31:0] h_q;
wire [13:0] fb_a; wire [3:0] fb_we; wire [31:0] fb_d; wire pal_we; wire [7:0] pal_a; wire [23:0] pal_d;
reg  [31:0] fb [0:16383]; reg [31:0] fb_q;
always @(posedge clk) begin : fbm integer k; for (k = 0; k < 4; k = k + 1) if (fb_we[k]) fb[fb_a][k*8 +: 8] <= fb_d[k*8 +: 8]; fb_q <= fb[fb_a]; end
reg vblank = 0; always begin #30000 vblank = 1; #5000 vblank = 0; end
wire opl_wr_v, opl_take, pcm_v, pcm_take; wire [16:0] opl_wr_d; wire [7:0] opl_status; wire [31:0] pcm_q; wire [23:0] pcm_step;

// the synth, and its share of the host port (doomnext_core.v)
wire g_req_t, g_ack_t, g_we, wt_rd_t, wt_rd_ack_t; wire [19:0] g_addr, wt_rd_addr; wire [3:0] g_be; wire [31:0] g_d, g_q, wt_rd_q;
sram_share share (.clk(clk_sys), .a_req_t(h_req_t), .a_ack_t(h_ack_t), .a_we(h_we), .a_addr(h_addr), .a_be(h_be), .a_d(h_d), .a_q(h_q),
	.b_req_t(wt_rd_t), .b_ack_t(wt_rd_ack_t), .b_addr(wt_rd_addr), .b_q(wt_rd_q),
	.m_req_t(g_req_t), .m_ack_t(g_ack_t), .m_we(g_we), .m_addr(g_addr), .m_be(g_be), .m_d(g_d), .m_q(g_q));
wire wt_wr, go48, late; wire [7:0] wt_a; wire [31:0] wt_d, wt_busy; wire signed [17:0] wt_l, wt_r;
wavetable synth (.clk(clk_sys), .clk_mem(clk), .reset(~run), .pause(pause), .go(go48), .wr(wt_wr), .wa(wt_a), .wd(wt_d), .busy(wt_busy),
	.rd_t(wt_rd_t), .rd_ack_t(wt_rd_ack_t), .rd_addr(wt_rd_addr), .rd_q(wt_rd_q), .out_l(wt_l), .out_r(wt_r), .late(late));
integer f_wt; initial f_wt = $fopen("wt.txt", "w");
always @(posedge clk_sys) begin if (go48 && run) $fwrite(f_wt, "%0d %0d\n", wt_l, wt_r); if (late) $display("%0t the synth was late", $time); end

game_sys dut (
	.wt_wr(wt_wr), .wt_a(wt_a), .wt_d(wt_d), .wt_busy(wt_busy),
	.clk(clk), .clk_sys(clk_sys), .run(run), .pause(pause), .settings(32'h0000_0008), .ev_wr(ev_wr), .ev_d(ev_d), .ev_full(),
	.rq_t(rq_t), .rq_addr(rq_addr), .rq_done_t(rq_done_t), .shown(shown),
	.h_req_t(g_req_t), .h_ack_t(g_ack_t), .h_we(g_we), .h_addr(g_addr), .h_be(g_be), .h_d(g_d), .h_q(g_q),
	.fb_a(fb_a), .fb_we(fb_we), .fb_d(fb_d), .fb_q(fb_q), .pal_we(pal_we), .pal_a(pal_a), .pal_d(pal_d), .vblank(vblank),
	.opl_wr_v(opl_wr_v), .opl_wr_d(opl_wr_d), .opl_wr_take(opl_take), .opl_status(opl_status),
	.pcm_q(pcm_q), .pcm_v(pcm_v), .pcm_take(pcm_take), .pcm_step(pcm_step),
	.sram_a(a), .sram_dout(dout), .sram_dout_en(den), .sram_din(dq), .sram_ce_n(ce_n), .sram_oe_n(oe_n), .sram_we_n(we_n), .sram_ub_n(ub_n), .sram_lb_n(lb_n));

sound_doom snd (.go48(go48), .wt_l(wt_l), .wt_r(wt_r), .clk(clk_sys), .reset(~run), .pause(pause), .opl_wr_v(opl_wr_v), .opl_wr_d(opl_wr_d), .opl_wr_take(opl_take), .opl_status(opl_status),
	.pcm_q(pcm_q), .pcm_v(pcm_v), .pcm_take(pcm_take), .pcm_step(pcm_step), .vol_music(8'd128), .vol_sfx(8'd128), .mono(1'b0), .lp_mode(2'd0),
	.pcm_l(), .pcm_r(), .pcm_ce(), .audio_l(), .audio_r());

// ---- the control CPU's part
task hwr(input [21:0] ad, input [31:0] d, input [3:0] be); begin
	@(posedge clk_sys); h_addr <= ad[21:2]; h_d <= d; h_be <= be; h_we <= 1; h_req_t <= ~h_req_t;
	@(posedge clk_sys); while (h_req_t != h_ack_t) @(posedge clk_sys);
end endtask
task hrd(input [21:0] ad, output [31:0] d); begin
	@(posedge clk_sys); h_addr <= ad[21:2]; h_we <= 0; h_req_t <= ~h_req_t;
	@(posedge clk_sys); while (h_req_t != h_ack_t) @(posedge clk_sys);
	d = h_q;
end endtask
function [7:0] byte_at(input [21:0] ad); byte_at = ad[0] ? mem[ad[21:1]][15:8] : mem[ad[21:1]][7:0]; endfunction

reg [7:0] file [0:4095];
integer fsize = 0, n, k;
reg [31:0] op, at, adr, cnt, w;
reg [8*40-1:0] txt;
reg done = 0;
reg [8*60-1:0] prog;                    // +prog=simtest_sim.hex: another program
task gettext(input [21:0] ad); begin txt = 0; k = 0; while (k < 40 && byte_at(ad + k) != 0) begin txt = {txt[8*39-1:0], byte_at(ad + k)}; k = k + 1; end end endtask

initial begin
	if (!$value$plusargs("prog=%s", prog)) prog = "hwtest_sim.hex";
	$readmemh(prog, mem);
	repeat (40) @(posedge clk_sys);
	// the host port alone
	hwr(22'h3F0000, 32'h12345678, 4'hF); hwr(22'h3F0000, 32'hAAAABBAA, 4'h2); hrd(22'h3F0000, w);
	if (w !== 32'h1234BB78) begin $display("host port: %h", w); $finish; end
	$display("host port good");
	run = 1;
	while (!done) begin
		@(posedge clk_sys);
		if (rq_t != rq_done_t) begin
			hrd(rq_addr + 0, op); hrd(rq_addr + 8, at); hrd(rq_addr + 12, adr); hrd(rq_addr + 16, cnt);
			w = 0;
			case (op)
				1: begin gettext(adr[21:0]); $display("%0t open '%0s' mode %0d", $time, txt, at); if (at == 1) fsize = 0; hwr(rq_addr + 24, fsize, 4'hF); end
				2: begin for (n = 0; n < cnt && at + n < fsize; n = n + 1) hwr(adr + n, {4{file[at + n]}}, 4'd1 << ((adr + n) & 3)); w = n; $display("%0t read %0d at %0d", $time, w, at); end
				3: begin for (n = 0; n < cnt; n = n + 1) file[at + n] = byte_at(adr + n); fsize = at + cnt; w = cnt; $display("%0t write %0d at %0d", $time, cnt, at); end
				6: begin gettext(adr[21:0]); $display("%0t log: %0s", $time, txt); end
				7: begin gettext(adr[21:0]); $display("%0t exit: %0s   (pin faults: %0d, pictures %0d)", $time, txt, bad_pins, shown); done = 1; end
			endcase
			hwr(rq_addr + 20, w, 4'hF);
			rq_done_t <= rq_t;
			@(posedge clk_sys);
		end
	end
	$writememh("frame.hex", fb);
	$finish;
end
initial begin #60000000 $display("timed out; pc %h shown %0d faults %0d", dut.cpu.IBusCachedPlugin_fetchPc_pcReg, shown, bad_pins); $writememh("frame.hex", fb); $finish; end

endmodule
