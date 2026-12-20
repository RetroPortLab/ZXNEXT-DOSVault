// NEXTDOSVAULT: the 4 MB SRAM, shared by the game CPU's two caches and the
// control CPU's host port.  Everything here runs on clk_mem (96 MHz).
//
// The pins work as NEXTOric's sequencer works them: an access has its
// address for two clocks (20.8 ns); a write's WE is low from the middle of
// the first to the middle of the second; OE goes low half a clock after the
// address; the data is taken at the end of the second clock by registers in
// the I/O blocks.  What differs (agreed with Tyke, 12 Dec 2026): the slots are
// not fixed, any access can follow any other; and a write after a read waits
// one clock more, so the SRAM is off the bus before the FPGA drives it.
//
// Requests are whole transactions: a cache line (8 words of 32 bits) or one
// 32-bit word.  A 32-bit word is two accesses, the low half first (little
// endian); a write skips a half with no byte enabled.
// Order: the host (rare), the data side, the instruction side, the span
// engine (0.26: span_engine.v; its reads are one halfword, its writes posted).
//
// The two game CPU ports follow VexRiscv's Wishbone bridge: a registered
// acknowledge a word; a burst's address is taken once, at its start.
//
// GPL-3.0

module sram_arb
(
	input             clk,
	input             reset,         // the game CPU is held: forget its requests

	// instruction side: lines only (32-bit word addresses)
	input             i_stb,
	input      [19:0] i_addr,
	output reg        i_ack = 0,
	output reg [31:0] i_q = 0,

	// data side
	input             d_stb,
	input             d_burst,       // a line
	input             d_we,
	input      [19:0] d_addr,
	input       [3:0] d_be,
	input      [31:0] d_d,
	output reg        d_ack = 0,
	output reg [31:0] d_q = 0,
	output            d_busy_o,      // (0.56) a data-side transaction taken and not yet done

	// the host port (clk_sys, in phase with clk): a toggle for each request,
	// whose address and data stay until its acknowledge
	input             h_req_t,
	output reg        h_ack_t = 0,
	input             h_we,
	input      [19:0] h_addr,
	input       [3:0] h_be,
	input      [31:0] h_d,
	output reg [31:0] h_q = 0,

	// the span engine: a read is one halfword (e_addr a byte address), a
	// write one 32-bit word with byte enables, posted
	input             e_stb,
	input             e_we,
	input      [21:0] e_addr,
	input       [3:0] e_be,
	input      [31:0] e_d,
	output reg        e_take = 0,
	output reg        e_rv = 0,
	output reg [15:0] e_q = 0,

	// SRAM pins
	output reg [20:0] sram_a = 0,
	output reg [15:0] sram_dout = 0,
	(* dont_touch = "true" *)
	output reg [15:0] sram_dout_en = 0,   // (a copy for each pin: each goes in its I/O block)
	input      [15:0] sram_din,
	output            sram_ce_n,
	output reg        sram_oe_n = 1,
	output reg        sram_we_n = 1,
	output reg        sram_ub_n = 0,
	output reg        sram_lb_n = 0
);

assign sram_ce_n = 1'b0;

localparam K_I = 2'd0, K_D = 2'd1, K_H = 2'd2, K_E = 2'd3;

// ---- the transaction being sent
reg        tv = 0;
reg  [1:0] t_kind = 0;
reg        t_we = 0;
reg [20:0] t_addr = 0;                // 16-bit word address
reg  [4:0] t_n = 0;                   // accesses still to send
reg [31:0] t_d = 0;
reg  [3:0] t_be = 0;

// a port is busy from its request's taking to the clock in which the CPU sees
// the last acknowledge: until then its strobe still shows the same request
reg        i_busy = 0, d_busy = 0;
assign d_busy_o = d_busy;
reg        i_last = 0, d_last = 0;    // with i_ack / d_ack: the transaction's last
reg        h_seen = 0;

// ---- the access on the pins
reg        acc = 0;                   // it is in its first clock
reg        rd_act = 0;                // a read is on the pins
reg        wr_go = 0;                 // a write's first clock

// reads on their way back: begun at edge k, in din_r after edge k + 2
reg        p0_v = 0, p1_v = 0, p2_v = 0;
reg        p0_hi = 0, p1_hi = 0, p2_hi = 0;
reg        p0_end = 0, p1_end = 0, p2_end = 0;
reg  [1:0] p0_kind = 0, p1_kind = 0, p2_kind = 0;

(* IOB = "TRUE" *) reg [15:0] din_r = 0;
reg [15:0] lo = 0;                    // the low half of the word arriving

wire launch = tv && !acc && !(t_we && rd_act);

// a write's accesses: one or two
function [5:0] wr_plan(input [3:0] be);     // {first access is the high half, count}
	wr_plan = (be[1:0] == 2'd0) ? {1'b1, 5'd1} : (be[3:2] == 2'd0) ? {1'b0, 5'd1} : {1'b0, 5'd2};
endfunction
wire [5:0] h_plan = wr_plan(h_be);
wire [5:0] d_plan = wr_plan(d_be);
wire [5:0] e_plan = wr_plan(e_be);

always @(posedge clk) begin
	din_r  <= sram_din;
	i_ack  <= 0; i_last <= 0;
	d_ack  <= 0; d_last <= 0;
	e_take <= 0; e_rv <= 0;

	// ---- taking a request
	if (!tv) begin
		if (h_req_t != h_seen) begin
			h_seen <= h_req_t;
			tv     <= 1;
			t_kind <= K_H;
			t_we   <= h_we;
			t_d    <= h_d;
			t_be   <= h_be;
			t_addr <= {h_addr, h_we & h_plan[5]};
			t_n    <= h_we ? h_plan[4:0] : 5'd2;
		end
		else if (d_stb && !d_busy && !reset) begin
			d_busy <= 1;
			t_kind <= K_D;
			t_we   <= d_we;
			t_d    <= d_d;
			t_be   <= d_be;
			if (d_we) begin
				// posted: the data is here, so the CPU can go on
				d_ack  <= 1; d_last <= 1;
				tv     <= |d_be;
				t_addr <= {d_addr, d_plan[5]};
				t_n    <= d_plan[4:0];
			end
			else begin
				tv     <= 1;
				t_addr <= {d_addr[19:3], d_burst ? 3'd0 : d_addr[2:0], 1'b0};
				t_n    <= d_burst ? 5'd16 : 5'd2;
			end
		end
		else if (i_stb && !i_busy && !reset) begin
			i_busy <= 1;
			tv     <= 1;
			t_kind <= K_I;
			t_we   <= 0;
			t_addr <= {i_addr[19:3], 4'd0};
			t_n    <= 5'd16;
		end
		else if (e_stb && !e_take && !reset) begin
			e_take <= 1;
			tv     <= e_we ? |e_be : 1'b1;
			t_kind <= K_E;
			t_we   <= e_we;
			t_d    <= e_d;
			t_be   <= e_be;
			t_addr <= e_we ? {e_addr[21:2], e_plan[5]} : e_addr[21:1];
			t_n    <= e_we ? e_plan[4:0] : 5'd1;
		end
	end

	// ---- the pins
	acc   <= 0;
	wr_go <= 0;
	p0_v  <= 0;
	if (launch) begin
		acc          <= 1;
		sram_a       <= t_addr;
		sram_ub_n    <= t_we ? ~(t_addr[0] ? t_be[3] : t_be[1]) : 1'b0;
		sram_lb_n    <= t_we ? ~(t_addr[0] ? t_be[2] : t_be[0]) : 1'b0;
		sram_dout    <= t_addr[0] ? t_d[31:16] : t_d[15:0];
		sram_dout_en <= {16{t_we}};
		rd_act       <= ~t_we;
		wr_go        <= t_we;
		p0_v         <= ~t_we;
		p0_hi        <= t_addr[0];
		p0_end       <= (t_n == 5'd1);
		p0_kind      <= t_kind;
		t_addr       <= t_addr + 21'd1;
		t_n          <= t_n - 5'd1;
		if (t_n == 5'd1) begin
			tv <= 0;
			if (t_we && t_kind == K_H) h_ack_t <= ~h_ack_t;
		end
	end
	else if (!acc) begin
		rd_act       <= 0;
		sram_dout_en <= 16'd0;
	end

	// ---- the words back
	p1_v <= p0_v; p1_hi <= p0_hi; p1_end <= p0_end; p1_kind <= p0_kind;
	p2_v <= p1_v; p2_hi <= p1_hi; p2_end <= p1_end; p2_kind <= p1_kind;
	if (p2_v) begin
		if (p2_kind == K_E) begin e_q <= din_r; e_rv <= ~reset; end
		else if (!p2_hi) lo <= din_r;
		else case (p2_kind)
			K_I: begin i_q <= {din_r, lo}; i_ack <= ~reset; i_last <= p2_end; end
			K_D: begin d_q <= {din_r, lo}; d_ack <= ~reset; d_last <= p2_end; end
			default: begin h_q <= {din_r, lo}; h_ack_t <= ~h_ack_t; end
		endcase
	end
	if (i_ack && i_last) i_busy <= 0;
	if (d_ack && d_last) d_busy <= 0;

	// (the host goes on: it loads the game while the game CPU is held.  The
	// hold is far longer than any transaction, so none is left over)
	if (reset) begin i_busy <= 0; d_busy <= 0; end
end

// WE and OE move half a clock after the address
always @(negedge clk) begin
	sram_we_n <= ~wr_go;
	sram_oe_n <= ~rd_act;
end

endmodule
