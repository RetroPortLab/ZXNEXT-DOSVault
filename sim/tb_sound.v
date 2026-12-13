// NEXTDOSVAULT: the sound in simulation: a note on the OPL2 (the hardware test's,
// 388 Hz by its numbers), then silence, then samples (a 1 kHz square wave at
// 11025 Hz, left only), written out at 48 kHz for sim/check_sound.py (xvlog -d SIMULATION).
`timescale 1ns/1ps
module tb_sound;
reg clk = 1; always #10.416 clk = ~clk;
reg clk_mem = 1; always #5.208 clk_mem = ~clk_mem;
reg reset = 1, pause = 0, mono = 0;
reg [16:0] oq [$]; wire take; reg ov = 0; reg [16:0] od = 0;
always @(posedge clk) begin if (take && ov) begin void'(oq.pop_front()); ov <= 0; end else begin ov <= oq.size() != 0; if (oq.size()) od <= oq[0]; end end
reg pv = 0; wire ptake; integer pn = 0;
wire signed [15:0] sq = (pn * 1000 * 2 / 11025) % 2 ? -16'sd8000 : 16'sd8000;
always @(posedge clk) if (ptake) pn = pn + 1;
wire signed [15:0] l, r; wire ce;
sound_doom dut (.go48(), .wt_l(18'sd0), .wt_r(18'sd0), .wt_rev(18'sd0), .wt_cho(18'sd0), .wide(1'b1), .reverb(2'd2), .chorus(2'd2), .bass(4'd4), .treble(4'd4), .clk_mem(clk_mem), .clk(clk), .reset(reset), .pause(pause), .opl_wr_v(ov), .opl_wr_d(od), .opl_wr_take(take), .opl_status(),
	.pcm_q({sq, 16'd0}), .pcm_v(pv), .pcm_take(ptake), .pcm_step(24'd3853518 / 1000), .vol_music(8'd128), .vol_sfx(8'd128), .mono(mono), .lp_mode(2'd0),
	.pcm_l(l), .pcm_r(r), .pcm_ce(ce), .audio_l(), .audio_r());
// (jtopl starts as unknowns, in simulation only, and they would go round in the reverb for ever)
initial begin force dut.mix.opl_l = 0; force dut.mix.opl_r = 0; #3000000 release dut.mix.opl_l; release dut.mix.opl_r; end
integer f;
always @(posedge clk) if (ce) $fwrite(f, "%0d %0d\n", l, r);
task w(input [8:0] a, input [7:0] d); oq.push_back({a[8], a[7:0], d}); endtask
initial begin
	f = $fopen("sound.txt", "w");
	#2000 reset = 0; #20000;
	w(9'h101, 8'hFF);                    // (an OPL3's second bank: dropped)
	for (int v = 0; v < 9; v++) w(8'hC0 + v, 0);      // (jtopl's reset leaves these as they were)
	w(1, 8'h20); w(8'h20, 8'h21); w(8'h23, 8'h21); w(8'h40, 8'h1A); w(8'h43, 8'h04); w(8'h60, 8'hF3); w(8'h63, 8'hF3); w(8'h80, 8'h55); w(8'h83, 8'h55);
	w(8'hC0, 8'h06); w(8'hA0, 8'h02); w(8'hB0, 8'h32);
	#40000000 w(8'hB0, 8'h12);           // 40 ms, then the key is up
	#40000000 w(8'h40, 8'h3F); w(8'h43, 8'h3F);
	#5000000 pv = 1; #20000000 mono = 1; #10000000 pause = 1; #5000000;
	$display("samples taken %0d", pn);
	$fclose(f); $finish;
end
endmodule
