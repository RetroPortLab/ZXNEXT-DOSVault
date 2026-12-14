// NEXTDOSVAULT: the link to the Next's Raspberry Pi Zero (accelerator
// header), v0.22's first step towards the Pi memory pager: the Pi's serial
// console (to start the Pi's program, pi/pilink.c) and a 16-bit parallel
// link with a speed test, so the pager's design can rest on figures measured
// on a real Next.  NEXTAmiga's pi_bridge.v is the model (same pins, same
// start-up), but the steps here are the pager's: runs of words, not single
// words.
//
// The Pi's GPIO n is accel_io[n]:
//   GPIO  0-13  AD13:0 } data, both directions (one side drives at a time)
//   GPIO 26-27  AD15:14 }
//   GPIO 14     the Pi's console TXD (into the FPGA)
//   GPIO 15     the Pi's console RXD (from the FPGA, while the firmware has the console)
//   GPIO 16-17  MODE, from the FPGA: 0 the FPGA reads, 1 the Pi pushes, 2 the FPGA writes, 3 report
//   GPIO 18-20  GAP, from the FPGA: how long the Pi waits between pushed words (0 none .. 7 most)
//   GPIO 21-22  left alone
//   GPIO 23     REQ, from the FPGA: toggles once per step
//   GPIO 24     ACK, from the Pi: copies REQ when the step is done; in a
//               push run, toggles once per word on its own
//   GPIO 25     READY, from the Pi: high while its program runs (pulled down)
//
// A test run (all start with two count steps: AD = count[15:0], then
// count[23:16], with MODE and GAP set, the FPGA driving AD):
//   mode 0, FPGA reads: per word the FPGA toggles REQ, the Pi drives the
//          next word and toggles ACK, the FPGA takes it.  (The pager's
//          page-in if the Pi cannot push.)
//   mode 1, the Pi pushes: one more REQ, then the Pi drives each word and
//          toggles ACK without waiting (its first toggle is the first
//          word); the FPGA takes AD as it was just before each ACK edge.  (The pager's page-in.)
//   mode 2, FPGA writes: per word the FPGA drives AD, waits, toggles REQ;
//          the Pi reads it and toggles ACK.  (The pager's write-back.)
// then the report: MODE 3 (set while REQ equals ACK, so a Pi waiting for
// MODE 3 and REQ != ACK cannot mistake a pushed word's ACK for it), FPGA
// lets go of AD, REQ: the Pi drives the
// number of wrong words it saw (mode 2) and ACKs; REQ: the Pi lets go, ACK.
// Word i of every run is (i * 0x9E37 + 0x1234) & 0xFFFF; both sides check.
//
// Registers (host_soc 0x28-0x2F, fw/hw.h's PI_*):
//   0 W a byte to the Pi's console (115200 baud)   R [8] still sending, [9] the Pi's TXD is high (a Pi is there)
//   1 R [8] a byte came from the console, [7:0] it (pops; 64 kept)
//   2 W [0] the console is the firmware's (GPIO 15 driven), [1] the link may arm,
//       [7:4] clocks the FPGA's data settles before REQ, [11:8] clocks from ACK to taking the Pi's data,
//       [15:12] a pushed word is AD as sampled this many clocks before its ACK edge was seen (1-3)
//     R [0] TXD high, [1] link armed (the Pi's program announced itself), [2] a run is going, [3] the last run timed out
//   3 W start a run: [1:0] mode, [4:2] GAP, [31:8] words (1 .. 16M)
//   4 R clocks (48 MHz) from the first word to the last
//   5 R words done
//   6 R the longest wait for one word, in clocks (the Pi's Linux pauses show here)
//   7 R [31:16] wrong words the Pi saw, [15:0] wrong words the FPGA saw
//
// GPL-3.0

module pi_link #(
	parameter UART_DIV = 416               // clk / 115200 - 1
)(
	input             clk,                 // clk_sys, 48 MHz
	input             reset,

	input             wr,                  // a register write (host_soc)
	input             rd,                  // a register read: pops register 1
	input       [2:0] a,
	input      [31:0] d,
	output reg [31:0] q,

	input      [27:0] pi_in,
	output     [27:0] pi_out,
	output     [27:0] pi_oe,
	output            armed_o          // (0.23) the Pi's program has announced itself: pi_pager.v may take the pins
);

// ------------------------------------------------------------------ inputs
reg  [2:0] ready_s = 0, ack_s = 0, txd_s = 3'b111;
reg [15:0] ad_s1 = 0, ad_s2 = 0;
always @(posedge clk) begin
	ready_s <= {ready_s[1:0], pi_in[25]};
	ack_s   <= {ack_s[1:0],   pi_in[24]};
	txd_s   <= {txd_s[1:0],   pi_in[14]};
	ad_s1   <= {pi_in[27:26], pi_in[13:0]};
	ad_s2   <= ad_s1;
end
wire [15:0] ad_in = ad_s2;               // in step with ack_s[1]

// ------------------------------------------------------------------ settings
reg        con_own = 0, enable = 0;
reg  [3:0] setup_n = 4'd9, latch_n = 4'd9, push_n = 4'd1;

// ------------------------------------------------------------------ console UART
reg  [9:0] tx_sr = 10'h3FF;
reg  [3:0] tx_n = 0;
reg  [9:0] tx_div = 0;
wire       tx_busy = (tx_n != 0);
always @(posedge clk) begin
	if (tx_busy) begin
		if (tx_div == UART_DIV) begin tx_div <= 0; tx_sr <= {1'b1, tx_sr[9:1]}; tx_n <= tx_n - 1'd1; end
		else tx_div <= tx_div + 1'd1;
	end
	if (wr && a == 3'd0 && !tx_busy) begin tx_sr <= {1'b1, d[7:0], 1'b0}; tx_n <= 4'd10; tx_div <= 0; end
end
wire txd_out = tx_sr[0];

reg  [9:0] rx_div = 0;
reg  [3:0] rx_n = 0;
reg  [7:0] rx_sr = 0;
reg        rx_go = 0;
reg  [7:0] rx_fifo [0:63];
reg  [5:0] rx_wp = 0, rx_rp = 0;
always @(posedge clk) begin
	if (!rx_go) begin
		if (!txd_s[2] && con_own) begin rx_go <= 1; rx_div <= UART_DIV[9:1]; rx_n <= 0; end   // start bit: to its middle
	end
	else if (rx_div == UART_DIV) begin
		rx_div <= 0;
		rx_n   <= rx_n + 1'd1;
		if (rx_n == 4'd0) begin if (txd_s[2]) rx_go <= 0; end                // a glitch, not a start bit
		else if (rx_n <= 4'd8) rx_sr <= {txd_s[2], rx_sr[7:1]};
		else begin
			rx_go <= 0;
			if (txd_s[2] && (rx_wp + 6'd1) != rx_rp) begin rx_fifo[rx_wp] <= rx_sr; rx_wp <= rx_wp + 6'd1; end
		end
	end
	else rx_div <= rx_div + 1'd1;
	if (rd && a == 3'd1 && rx_rp != rx_wp) rx_rp <= rx_rp + 6'd1;
end

// ------------------------------------------------------------------ the Pi's program announces itself
// as NEXTAmiga's: at least eight pulses on READY after the link was enabled,
// then READY high for 170 us (the pulses are much shorter), and high after that
reg  [3:0] pulses = 0;
reg [12:0] high_t = 0;
reg        armed = 0;
always @(posedge clk) begin
	if (!enable) begin pulses <= 0; high_t <= 0; armed <= 0; end
	else begin
		if (ready_s[1] & ~ready_s[2] & ~&pulses) pulses <= pulses + 1'd1;
		if (!ready_s[2]) high_t <= 0;
		else if (!high_t[12]) high_t <= high_t + 1'd1;
		if (!armed && pulses[3] && high_t[12]) armed <= 1;
		if (armed && !ready_s[2]) armed <= 0;
	end
end

assign armed_o = armed;

// ------------------------------------------------------------------ runs
localparam S_IDLE = 4'd0, S_CNT0 = 4'd1, S_CNT1 = 4'd2, S_SETUP = 4'd3, S_WAIT = 4'd4,
           S_RWORD = 4'd5, S_PUSH = 4'd6, S_WWORD = 4'd7, S_REP0 = 4'd8, S_REP1 = 4'd9,
           S_LATCH = 4'd10, S_REP2 = 4'd11;

reg  [3:0] st = S_IDLE, after = S_IDLE;
reg  [1:0] mode = 0;
reg  [2:0] gap = 0;
reg [23:0] count = 0, done = 0;
reg [15:0] ad_o = 0;
reg        ad_oe = 0, req_o = 0;
reg  [1:0] mode_o = 0;
reg  [3:0] wait_n = 0;
reg [31:0] clocks = 0, longest = 0, since = 0;
reg [15:0] err_f = 0, err_p = 0;
reg [15:0] want = 16'h1234;
reg        timed_out = 0;
reg [25:0] idle_t = 0;                   // no answer for 1.4 s: the run ends
reg        timing = 0;

wire ack_edge  = ack_s[1] ^ ack_s[2];
wire ack_match = (ack_s[2] == req_o);    // the Pi has done the step
wire busy      = (st != S_IDLE);

// a pushed word is taken from AD as it was push_n samples before its ACK
// edge was seen (1: the last sample before it): the Pi puts the next word
// on AD soon after its ACK edge, so AD after the edge can no longer be trusted
reg [15:0] ad_h1 = 0, ad_h2 = 0, ad_h3 = 0;
always @(posedge clk) begin ad_h1 <= ad_in; ad_h2 <= ad_h1; ad_h3 <= ad_h2; end
wire [15:0] ad_push = (push_n == 4'd3) ? ad_h3 : (push_n == 4'd2) ? ad_h2 : ad_h1;
wire take_push = (st == S_PUSH) & ack_edge;

always @(posedge clk) begin
	if (timing) clocks <= clocks + 1'd1;
	if (timing) since  <= since + 1'd1;
	if (busy) idle_t <= idle_t + 1'd1;

	if (wr && a == 3'd2) begin
		con_own <= d[0]; enable <= d[1];
		setup_n <= d[7:4]; latch_n <= d[11:8]; push_n <= (d[15:12] == 0) ? 4'd1 : (d[15:12] > 3) ? 4'd3 : d[15:12];
	end

	if (reset || !armed) begin
		st <= S_IDLE; ad_oe <= 0; timing <= 0; req_o <= ack_s[2];
	end
	else if (busy && idle_t[25]) begin
		st <= S_IDLE; ad_oe <= 0; timing <= 0; timed_out <= 1;
	end
	else case (st)
	S_IDLE: begin
		req_o <= ack_s[2];               // the two start alike
		if (wr && a == 3'd3) begin
			mode <= d[1:0]; gap <= d[4:2]; count <= d[31:8];
			mode_o <= d[1:0];
			done <= 0; clocks <= 0; longest <= 0; since <= 0;
			err_f <= 0; err_p <= 0; want <= 16'h1234; timed_out <= 0; idle_t <= 0;
			ad_o <= d[23:8]; ad_oe <= 1;
			wait_n <= setup_n; after <= S_CNT0; st <= S_SETUP;
		end
	end
	// FPGA drives AD: settle, then REQ, then wait for ACK
	S_SETUP: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin req_o <= ~req_o; idle_t <= 0; st <= S_WAIT; end
	S_WAIT:  if (ack_match) st <= after;
	S_CNT0: begin ad_o <= {8'd0, count[23:16]}; wait_n <= setup_n; after <= S_CNT1; st <= S_SETUP; end
	S_CNT1: begin
		timing <= 1; since <= 0;
		case (mode)
		2'd0: begin ad_oe <= 0; wait_n <= setup_n; after <= S_LATCH; st <= S_SETUP; end
		2'd1: begin ad_oe <= 0; req_o <= ~req_o; idle_t <= 0; st <= S_PUSH; end
		default: begin ad_o <= want; wait_n <= setup_n; after <= S_WWORD; st <= S_SETUP; end
		endcase
	end
	// mode 0: ACK has come; the Pi's word is taken latch_n clocks later
	S_LATCH: begin wait_n <= latch_n; st <= S_RWORD; end
	S_RWORD: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin
		if (ad_in != want) err_f <= err_f + 1'd1;
		want <= want + 16'h9E37;
		done <= done + 1'd1;
		if (since > longest) longest <= since;
		since <= 0;
		if (done + 1'd1 == count) begin timing <= 0; mode_o <= 2'd3; wait_n <= setup_n; after <= S_REP0; st <= S_SETUP; end
		else begin req_o <= ~req_o; idle_t <= 0; after <= S_LATCH; st <= S_WAIT; end
	end
	// mode 1: the Pi's first ACK answers the REQ; each one after it is a word
	S_PUSH: begin
		if (take_push) begin
			if (ad_push != want) err_f <= err_f + 1'd1;
			want <= want + 16'h9E37;
			done <= done + 1'd1;
			idle_t <= 0;
			if (since > longest) longest <= since;
			since <= 0;
			if (done + 1'd1 == count) begin timing <= 0; mode_o <= 2'd3; req_o <= ack_s[1]; wait_n <= setup_n; after <= S_REP0; st <= S_SETUP; end
		end
	end
	// mode 2: the Pi has read the word
	S_WWORD: begin
		want <= want + 16'h9E37;
		ad_o   <= want + 16'h9E37;
		done   <= done + 1'd1;
		if (since > longest) longest <= since;
		since <= 0;
		if (done + 1'd1 == count) begin timing <= 0; ad_oe <= 0; mode_o <= 2'd3; wait_n <= setup_n; after <= S_REP0; st <= S_SETUP; end
		else begin wait_n <= setup_n; after <= S_WWORD; st <= S_SETUP; end
	end
	// the report: the Pi drives its count of wrong words
	S_REP0: begin ad_oe <= 0; wait_n <= latch_n; st <= S_REP1; end
	S_REP1: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin err_p <= ad_in; wait_n <= setup_n; after <= S_REP2; st <= S_SETUP; end
	S_REP2: begin st <= S_IDLE; mode_o <= 2'd0; end
	default: st <= S_IDLE;
	endcase
end

// ------------------------------------------------------------------ pins
wire on = armed;
assign pi_out = {ad_o[15:14], 2'b00, req_o, 2'b00, gap, mode_o, txd_out, 1'b0, ad_o[13:0]};
assign pi_oe  = {{2{on & ad_oe}}, 2'b00, on, 2'b00, {5{on}}, con_own, 1'b0, {14{on & ad_oe}}};

// ------------------------------------------------------------------ reads
always @(*) begin
	case (a)
	3'd0: q = {22'd0, txd_s[2], tx_busy, 8'd0};
	3'd1: q = (rx_rp != rx_wp) ? {23'd0, 1'b1, rx_fifo[rx_rp]} : 32'd0;
	3'd2: q = {28'd0, timed_out, busy, armed, txd_s[2]};
	3'd3: q = {8'd0, count};
	3'd4: q = clocks;
	3'd5: q = {8'd0, done};
	3'd6: q = longest;
	default: q = {err_p, err_f};
	endcase
end

endmodule
