// NEXTDOSVAULT: the Pi memory pager (v0.23).  The game CPU sees 64 MB more
// memory at 0x0100_0000 (0x8100_0000 not cached), kept on the Next's Pi Zero
// (pi/pilink.c's page store) in 4 KB pages.  The pages in use are held in a
// pool in the SRAM that the game sets aside: sets x 4 ways x 4 KB.  A miss
// holds the CPU while the page comes from the Pi (the Pi pushes it: about
// 0.2 ms) and, if the page it replaces was written to, that one goes back
// first (the core writes it: about 1 ms).  Only the data side: code is not
// run from paged memory.
//
// Between the CPU's data bus and sram_arb's data port, on clk_mem.  A
// one-page TLB translates with no added clock while accesses stay in one
// page; a change of page looks up the four ways' tags (one block RAM,
// 256 x 64: valid, dirty, page) in two clocks.
//
// The link is pi_link.v's (same pins, same steps, at 96 MHz here); the pager
// takes the pins while it is on and the Pi's program has announced itself.
// Page steps have GAP 7: MODE 1 page in (2048 words and a checksum pushed),
// MODE 2 page out (2048 words and a checksum written; the report says whether
// the Pi kept it), MODE 0 clear (the report is the store's size in 64 KB).
// A bad checksum is tried again, up to 8 times.
//
// Registers (game CPU 0xE000_0000 + 4n):
//   0 W the pool's SRAM address (byte; a multiple of its size)
//     R [0] the Pi is there (its program runs), [1] on, [2] busy, [3] failed (the Pi stopped answering),
//       [4] register 7 is there (0.53), [5] streamed page outs are there (0.61)
//   1 W [8:0] sets (1, 2, 4 .. 256: the pool is sets x 16 KB), [31] on (clears the store and the pool)
//   2 R the store's size, in 64 KB (1024: 64 MB)
//   3 R pages in      4 R pages out      5 R checksums that failed      6 R clocks the CPU was held
//   7 W (0.53) [31:30] 1: page [13:0] to the Pi now if it was written (it stays, clean);
//       2: page [13:0] let go (to the Pi first if it was written), so the next use fetches
//       it again; 3: ring the Pi with [23:0] (a step with GAP 6, MODE 0: the Pi's program
//       answers in the report).  Busy (register 0 [2]) until done.
//     R the last ring's answer
//   2 W (0.61) [4:0] the shortest hold of a streamed word, in clocks (0: page outs one word a step, as before)
//     R [10:0] the store's size in 64 KB, [20:16] the hold now, [21] the Pi takes streamed page outs
//
// (0.61) Streamed page outs.  A page out used to be a step per 16-bit word (the
// core drives AD, REQ, the Pi reads it and ACKs: about 1-2 ms a page, the
// slowest part of every paged game).  If the Pi's program says it can (bit 15
// of its answer when the store is cleared), and the count's second step has
// AD bit 15 set, the words come without ACKs: per word the core takes VALID
// (GAP bit 2) low, puts the word on AD and its number [2:0] on {GAP[1:0], REQ},
// then takes VALID high and holds it for `hold` clocks.  The Pi reads the pins
// as fast as it can and keeps each new number seen with VALID high; a number
// skipped (a pause on the Pi) or a bad checksum and the report says so: the
// page is sent again with a longer hold (+2), the 5th try a step a word.
// After 64 good pages the hold comes down by 1, to the shortest set.
// The end: VALID low, MODE 3, then the usual report step.
//
// GPL-3.0

module pi_pager
(
	input             clk,             // clk_mem, 96 MHz
	input             rst,
	input             armed,           // pi_link.v: the Pi's program has announced itself (any clock)

	// registers
	input             r_wr,
	input       [2:0] r_a,
	input      [31:0] r_d,
	output reg [31:0] r_q,

	// the CPU's data side (word addresses), as game_sys.v sees it
	input             c_stb,           // an SRAM access (not the registers)
	input             c_burst,
	input             c_we,
	input      [29:0] c_adr,
	input       [3:0] c_be,
	input      [31:0] c_d,
	output            c_ack,
	output     [31:0] c_q,

	// sram_arb.v's data port
	output            a_stb,
	output            a_burst,
	output            a_we,
	output     [19:0] a_addr,
	output      [3:0] a_be,
	output     [31:0] a_d,
	input             a_ack,
	input      [31:0] a_q,
	input             a_busy,          // (0.56) sram_arb.v: a data-port transaction taken and not yet done

	// the Pi's header
	input      [27:0] pi_in,
	output     [27:0] pi_out,
	output     [27:0] pi_oe,
	output            own              // the pins are the pager's
);

// ------------------------------------------------------------------ settings
reg        on = 0;
reg  [7:0] set_mask = 0;               // sets - 1
reg  [9:0] pool_pg = 0;                // the pool's first 4 KB page in the SRAM
reg [10:0] store64 = 0;
reg [31:0] n_in = 0, n_out = 0, n_bad = 0, n_held = 0;
reg        failed = 0;
reg  [1:0] cmd = 0;                    // (0.53) register 7's request, waiting
reg [23:0] cmd_v = 0;
reg [15:0] bell_q = 0;
reg        c_op = 0;                   // the page step is register 7's (not a miss's)
reg        s_ok = 0;                   // (0.61) the Pi takes streamed page outs
reg  [4:0] s_min = 5'd12, s_hold = 5'd16;
reg  [5:0] s_good = 0;
reg        s_on = 0;                   // this step is streamed
reg        s_req0 = 0;                 // REQ (= ACK) when the stream started
reg [31:0] nx_word = 0;                // the next 32-bit word, read ahead
reg        nx_ok = 0;

(* ASYNC_REG = "TRUE" *) reg [2:0] armed_s = 0;
always @(posedge clk) armed_s <= {armed_s[1:0], armed};
wire ready = armed_s[2] & ~failed;
assign own = on & armed_s[2];

// ------------------------------------------------------------------ the CPU's address
// byte address bits 30:24 1 .. 4 (bit 31: the uncached copy): paged
wire        c_pgd  = on & (c_adr[28:26] == 3'd0) & (c_adr[25:22] != 4'd0) & (c_adr[25:22] <= 4'd4);
wire  [3:0] c_hi   = c_adr[25:22] - 4'd1;                 // byte address bits 27:24, less the 0x0100_0000
wire [13:0] vpage  = {c_hi[1:0], c_adr[21:10]};          // the page in the 64 MB: 16384 of them
wire  [7:0] vset   = vpage[7:0] & set_mask;

// ------------------------------------------------------------------ the TLB: one page
reg        tlb_v = 0, tlb_d = 0;
reg [13:0] tlb_pg = 0;
reg  [9:0] tlb_ph = 0;                 // its 4 KB page in the SRAM
wire       tlb_hit = tlb_v & (tlb_pg == vpage) & (~c_we | tlb_d);

// ------------------------------------------------------------------ tags: 256 sets x 4 ways x 16 bits {valid, dirty, page}
(* ram_style = "block" *) reg [63:0] tags [0:255];
reg  [7:0] t_a = 0;
reg [63:0] t_q = 0;
reg        t_we = 0;
reg [63:0] t_wd = 0;
always @(posedge clk) begin
	if (t_we) tags[t_a] <= t_wd;
	t_q <= tags[t_a];
end
// pseudo-LRU, 3 bits a set
(* ram_style = "distributed" *) reg [2:0] lru [0:255];
wire [2:0] lru_q = lru[t_a];
function [1:0] victim(input [2:0] b); victim = b[0] ? {1'b1, b[2]} : {1'b0, b[1]}; endfunction
// after way w is used, the tree points away from it
function [2:0] touch2(input [2:0] b, input [1:0] w);
	touch2 = w[1] ? {~w[0], b[1], 1'b0} : {b[2], ~w[0], 1'b1};
endfunction

// ------------------------------------------------------------------ the link (as pi_link.v, at 96 MHz)
reg  [2:0] ack_s = 0;
reg [15:0] ad_s1 = 0, ad_s2 = 0, ad_h1 = 0, ad_h2 = 0;
always @(posedge clk) begin
	ack_s <= {ack_s[1:0], pi_in[24]};
	ad_s1 <= {pi_in[27:26], pi_in[13:0]};
	ad_s2 <= ad_s1;
	ad_h1 <= ad_s2;
	ad_h2 <= ad_h1;
end
wire [15:0] ad_in    = ad_s2;          // in step with ack_s[1]
wire        ack_edge = ack_s[1] ^ ack_s[2];
reg  [15:0] ad_o = 0;
reg         ad_oe = 0, req_o = 0;
reg   [1:0] mode_o = 0;
reg   [2:0] gap_o = 0;
assign pi_out = {ad_o[15:14], 2'b00, req_o, 2'b00, gap_o, mode_o, 2'b00, ad_o[13:0]};
assign pi_oe  = own ? {{2{ad_oe}}, 2'b00, 1'b1, 2'b00, 5'h1F, 2'b00, {14{ad_oe}}} : 28'd0;

// ------------------------------------------------------------------ the pager
localparam P_IDLE = 5'd0, P_LOOK = 5'd1, P_CMP = 5'd2, P_DIRTY = 5'd3, P_WB_RD = 5'd4, P_WB_LO = 5'd5,
           P_WB_HI = 5'd6, P_WB_SUM = 5'd7, P_IN = 5'd8, P_IN_WR = 5'd9, P_REP = 5'd10, P_REP_T = 5'd11,
           P_REL = 5'd12, P_DONE = 5'd13, P_CNT0 = 5'd14, P_CNT1 = 5'd15, P_STEP = 5'd16, P_WAIT = 5'd17,
           P_CLR = 5'd18, P_CLRT = 5'd19, P_TOUT = 5'd20, P_CLOOK = 5'd21, P_CCMP = 5'd22,
           P_S0 = 5'd23, P_S1 = 5'd24, P_S2 = 5'd25;
localparam S_SET = 5'd2;               // (0.61) clocks between VALID, AD and VALID
localparam L_CLR = 2'd0, L_IN = 2'd1, L_OUT = 2'd2, L_BELL = 2'd3;
reg  [4:0] st = P_IDLE, ret = P_IDLE;
reg  [1:0] op = L_CLR;                 // the page step being made
reg  [4:0] wait_n = 0;
reg [13:0] op_pg = 0;                  // its page in the store
reg  [9:0] op_ph = 0;                  // its page in the SRAM
reg  [1:0] way = 0;
reg [11:0] wi = 0;                     // words (16-bit) done
reg [15:0] sum = 0;
reg  [3:0] tries = 0;
wire       s_use = s_ok & (s_hold != 5'd0) & (tries < 4'd4);   // (0.61) a page out streamed
reg [27:0] idle_t = 0;
reg [31:0] wb_word = 0;
reg [15:0] lo_word = 0;
reg        fifo_bad = 0;
reg  [7:0] clr_set = 0;
reg  [9:0] wi_w = 0;                   // the 32-bit word of the page being written

// the pager's own SRAM accesses
reg        p_stb = 0, p_we = 0;
reg  [9:0] p_wa = 0;                   // 32-bit word in the page
reg [31:0] p_d = 0;

// what is pushed waits here for the SRAM: 16 words of 32 bits
(* ram_style = "distributed" *) reg [31:0] fq [0:15];
reg  [4:0] fq_w = 0, fq_r = 0;
wire       fq_e = (fq_w == fq_r);

wire pass = (st == P_IDLE) & c_stb & c_pgd & tlb_hit;
wire phys = c_stb & ~c_pgd;
// (0.56) the data port has one owner at a time.  The pager takes it only when
// no transaction is under way there (a_busy low), and keeps the CPU off it
// until its own are done; every acknowledge goes to the owner.  (Before, the
// CPU's unpaged accesses went on beside the pager's own, and an acknowledge
// could reach the wrong side: a word lost or written to the wrong place.)
reg  p_own = 0;
wire grab  = p_stb & ~a_busy;          // the pager's turn starts with this clock
wire pg_on = p_own | grab;
wire pa    = a_ack & p_own;            // an acknowledge of the pager's own
assign a_stb   = pg_on ? p_stb : (phys | pass);
assign a_burst = pg_on ? 1'b0 : c_burst;
assign a_we    = pg_on ? p_we : c_we;
assign a_addr  = pg_on ? {op_ph, p_wa} : pass ? {tlb_ph, c_adr[9:0]} : c_adr[19:0];
assign a_be    = pg_on ? 4'hF : c_be;
assign a_d     = pg_on ? p_d : c_d;
assign c_ack   = a_ack & ~p_own;
assign c_q     = a_q;

wire hold = c_stb & c_pgd & ~tlb_hit;  // the CPU waits for the pager

// one link step out: AD driven with ad_o, REQ, wait for ACK
task step_out; begin ad_oe <= 1; wait_n <= 5'd18; st <= P_STEP; end endtask

wire [15:0] tag0 = t_q[15:0], tag1 = t_q[31:16], tag2 = t_q[47:32], tag3 = t_q[63:48];
wire  [3:0] hitw = {tag3[15] & tag3[13:0] == vpage, tag2[15] & tag2[13:0] == vpage,
                    tag1[15] & tag1[13:0] == vpage, tag0[15] & tag0[13:0] == vpage};
wire  [3:0] valw = {tag3[15], tag2[15], tag1[15], tag0[15]};
wire  [1:0] hit_n = hitw[3] ? 2'd3 : hitw[2] ? 2'd2 : hitw[1] ? 2'd1 : 2'd0;
wire  [1:0] free_n = ~valw[0] ? 2'd0 : ~valw[1] ? 2'd1 : ~valw[2] ? 2'd2 : 2'd3;
wire  [1:0] vict = (&valw) ? victim(lru_q) : free_n;
wire [15:0] vtag = t_q[vict*16 +: 16];

always @(posedge clk) begin
	t_we <= 0;
	if (st != P_IDLE) idle_t <= idle_t + 1'd1;
	if (hold) n_held <= n_held + 1'd1;
	if (pa) p_stb <= 0;
	p_own <= (p_own & (p_stb | a_busy)) | grab;

	// registers
	if (r_wr && r_a == 3'd0) pool_pg <= r_d[21:12];
	if (r_wr && r_a == 3'd7) begin cmd <= r_d[31:30]; cmd_v <= r_d[23:0]; end
	if (r_wr && r_a == 3'd2) begin s_min <= r_d[4:0]; s_hold <= (r_d[4:0] == 5'd0) ? 5'd0 : (r_d[4:0] > 5'd16) ? r_d[4:0] : 5'd16; end
	if (pa && s_on) begin nx_word <= a_q; nx_ok <= 1; end
	if (r_wr && r_a == 3'd1) begin
		set_mask <= r_d[8:0] - 1'd1;
		on <= r_d[31];
		tlb_v <= 0;
		if (r_d[31]) begin n_in <= 0; n_out <= 0; n_bad <= 0; n_held <= 0; failed <= 0; clr_set <= 0; s_ok <= 0; st <= P_CLR; end
	end

	if (rst) begin
		on <= 0; st <= P_IDLE; tlb_v <= 0; p_stb <= 0; ad_oe <= 0; failed <= 0; s_on <= 0;
	end
	else if (!own && st != P_IDLE && st != P_CLR) begin
		// the Pi went away (or the pager was turned off) in the middle: give up
		st <= P_IDLE; ad_oe <= 0; failed <= on; p_stb <= 0; s_on <= 0;
	end
	else if (st != P_IDLE && idle_t[27]) begin
		st <= P_IDLE; ad_oe <= 0; failed <= 1; p_stb <= 0; s_on <= 0;   // 1.4 s without an answer
	end
	else case (st)
	P_IDLE: begin
		req_o <= ack_s[2]; mode_o <= 0; gap_o <= 0; idle_t <= 0;
		if (hold && !failed) begin t_a <= vset; st <= P_LOOK; end
		else if (cmd != 2'd0 && failed) cmd <= 0;
		else if (cmd == 2'd3) begin
			// (0.53) the ring: a step of its own
			cmd <= 0; c_op <= 1; op <= L_BELL; tries <= 0;
			ad_o <= cmd_v[15:0]; mode_o <= 2'd0; gap_o <= 3'd6;
			ret <= P_CNT0; step_out;
		end
		else if (cmd != 2'd0) begin t_a <= cmd_v[7:0] & set_mask; st <= P_CLOOK; end
		else if (hold && failed) begin
			// no Pi: the page reads as whatever the pool holds, so the game can see failed and stop
			tlb_v <= 1; tlb_d <= 1; tlb_pg <= vpage; tlb_ph <= pool_pg;
		end
	end
	P_LOOK: st <= P_CMP;               // the tags are read
	// (0.53) register 7: a page sent or let go
	P_CLOOK: st <= P_CCMP;
	P_CCMP: begin : ccmp
		reg [3:0] hw;
		reg [1:0] hn;
		hw = {tag3[15] & tag3[13:0] == cmd_v[13:0], tag2[15] & tag2[13:0] == cmd_v[13:0],
		      tag1[15] & tag1[13:0] == cmd_v[13:0], tag0[15] & tag0[13:0] == cmd_v[13:0]};
		hn = hw[3] ? 2'd3 : hw[2] ? 2'd2 : hw[1] ? 2'd1 : 2'd0;
		if (tlb_pg == cmd_v[13:0]) tlb_v <= 0;
		way <= hn;
		if (hw == 4'd0) begin cmd <= 0; st <= P_IDLE; end
		else if (t_q[hn*16 + 14]) begin
			// written: to the Pi first
			c_op <= 1; op <= L_OUT; tries <= 0;
			op_pg <= cmd_v[13:0]; op_ph <= pool_pg | {t_a, hn};
			ad_o <= {2'b00, cmd_v[13:0]}; mode_o <= 2'd2; gap_o <= 3'd7;
			ret <= P_CNT0; step_out;
		end
		else begin
			if (cmd == 2'd2) begin t_wd <= t_q & ~(64'hFFFF << (hn*16)); t_we <= 1; end
			cmd <= 0; st <= P_IDLE;
		end
	end
	P_CMP: begin
		if (|hitw) begin
			lru[t_a] <= touch2(lru_q, hit_n);
			tlb_v <= 1; tlb_pg <= vpage; tlb_ph <= pool_pg | {t_a, hit_n}; tlb_d <= t_q[hit_n*16 + 14] | c_we;
			if (c_we && !t_q[hit_n*16 + 14]) begin t_wd <= t_q | (64'd1 << (hit_n*16 + 14)); t_we <= 1; end
			st <= P_IDLE;
		end
		else begin
			way <= vict; tries <= 0;
			op_ph <= pool_pg | {t_a, vict};
			tlb_v <= 0;
			if (vtag[15] && vtag[14]) begin op_pg <= vtag[13:0]; op <= L_OUT; end
			else begin op_pg <= vpage; op <= L_IN; end
			ret <= P_CNT0; ad_o <= (vtag[15] && vtag[14]) ? {2'b00, vtag[13:0]} : {2'b00, vpage};
			mode_o <= (vtag[15] && vtag[14]) ? 2'd2 : 2'd1; gap_o <= 3'd7;
			step_out;
		end
	end
	// the pool and the store cleared
	P_CLR: begin
		t_a <= clr_set; t_wd <= 0; t_we <= 1;
		clr_set <= clr_set + 1'd1;
		if (clr_set == 8'd255) begin
			if (!armed_s[2]) st <= P_IDLE;     // no Pi: nothing to clear
			else begin op <= L_CLR; tries <= 0; mode_o <= 2'd0; gap_o <= 3'd7; ad_o <= 0; ret <= P_CNT0; idle_t <= 0; st <= P_CLRT; end
		end
	end
	P_CLRT: if (own) step_out;          // (the pins are ours once armed is seen here)
	// a step: settle, REQ, wait
	P_STEP: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin req_o <= ~req_o; st <= P_WAIT; end
	P_WAIT: if (ack_s[2] == req_o) begin idle_t <= 0; st <= ret; end
	// the count's second step
	P_CNT0: begin
		ad_o <= (op == L_BELL) ? {8'd0, cmd_v[23:16]} : {op == L_OUT && s_use, 15'd0};
		s_on <= (op == L_OUT) & s_use;
		ret <= P_CNT1; step_out;
	end
	P_CNT1: begin
		wi <= 0; sum <= 16'h5AA5 + op_pg; fq_w <= 0; fq_r <= 0; fifo_bad <= 0;
		case (op)
		L_IN:  begin ad_oe <= 0; req_o <= ~req_o; st <= P_IN; end
		L_OUT: begin
			p_wa <= 0; p_we <= 0; p_stb <= 1; nx_ok <= 0;
			if (s_on) begin
				// (0.61) streamed: VALID low first (GAP 7 was showing)
				s_req0 <= req_o; gap_o[2] <= 0; wait_n <= S_SET; st <= P_S0;
			end
			else st <= P_WB_RD;
		end
		default: begin ad_oe <= 0; mode_o <= 2'd3; ret <= P_REP; wait_n <= 5'd18; st <= P_STEP; end
		endcase
	end
	// page in: each ACK edge is a word, taken as AD was two samples before
	P_IN: begin
		if (ack_edge) begin
			idle_t <= 0;
			wi <= wi + 1'd1;
			if (wi == 12'd2048) begin
				// the checksum
				if (ad_h1 != sum) fifo_bad <= 1;
				mode_o <= 2'd3; req_o <= ack_s[1];
				ret <= P_REP; wait_n <= 5'd18; st <= P_STEP;
			end
			else begin
				sum <= sum + ad_h1;
				if (!wi[0]) lo_word <= ad_h1;
				else begin
					fq[fq_w[3:0]] <= {ad_h1, lo_word};
					fq_w <= fq_w + 1'd1;
					if (fq_w - fq_r == 5'd16) fifo_bad <= 1;
				end
			end
		end
	end
	// page out: a 32-bit word from the SRAM, then its two halves
	P_WB_RD: if (pa) begin wb_word <= a_q; ad_o <= a_q[15:0]; ret <= P_WB_LO; step_out; end
	P_WB_LO: begin sum <= sum + ad_o; ad_o <= wb_word[31:16]; ret <= P_WB_HI; step_out; end
	P_WB_HI: begin
		sum <= sum + ad_o;
		if (p_wa == 10'd1023) begin ad_o <= sum + ad_o; ret <= P_WB_SUM; step_out; end
		else begin p_wa <= p_wa + 1'd1; p_stb <= 1; st <= P_WB_RD; end
	end
	P_WB_SUM: begin ad_oe <= 0; mode_o <= 2'd3; ret <= P_REP; wait_n <= 5'd18; st <= P_STEP; end
	// (0.61) a streamed page out: word wi (2048: the checksum) with VALID low
	P_S0: if (wait_n != 0) wait_n <= wait_n - 1'd1;
	else if (wi[11] || wi[0] || nx_ok) begin : s0
		reg [15:0] v;
		v = wi[11] ? sum : wi[0] ? wb_word[31:16] : nx_word[15:0];
		if (!wi[11] && !wi[0]) begin
			wb_word <= nx_word; nx_ok <= 0;
			if (p_wa != 10'd1023) begin p_wa <= p_wa + 1'd1; p_stb <= 1; end
		end
		if (!wi[11]) sum <= sum + v;
		ad_o <= v; ad_oe <= 1;
		{gap_o[1:0], req_o} <= wi[2:0];
		wait_n <= S_SET; st <= P_S1;
	end
	// the word and its number are on the pins: VALID
	P_S1: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin gap_o[2] <= 1; wait_n <= s_hold; st <= P_S2; end
	P_S2: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin
		gap_o[2] <= 0;
		if (wi[11]) begin
			// the end: MODE 3 and AD let go; the report step's REQ makes it differ from ACK
			ad_oe <= 0; mode_o <= 2'd3; req_o <= s_req0; s_on <= 0;
			idle_t <= 0; ret <= P_REP; wait_n <= 5'd18; st <= P_STEP;
		end
		else begin wi <= wi + 1'd1; wait_n <= S_SET; st <= P_S0; end
	end
	// the report: the Pi drives it
	P_REP: begin wait_n <= 5'd18; st <= P_REP_T; end
	P_REP_T: if (wait_n != 0) wait_n <= wait_n - 1'd1; else begin
		if (op == L_CLR) begin store64 <= ad_in[10:0]; s_ok <= ad_in[15]; end
		if (op == L_BELL) bell_q <= ad_in;
		if (op == L_OUT && ad_in != 0) fifo_bad <= 1;
		ret <= P_REL; ad_oe <= 0; wait_n <= 5'd18; st <= P_STEP;
	end
	// the last step: the Pi lets go of AD
	P_REL: begin
		mode_o <= 2'd0;
		if (fifo_bad && tries != 4'd8) begin
			// again
			n_bad <= n_bad + 1'd1; tries <= tries + 1'd1;
			if (op == L_OUT && s_use) begin s_hold <= (s_hold > 5'd29) ? 5'd31 : s_hold + 5'd2; s_good <= 0; end
			ad_o <= {2'b00, op_pg}; mode_o <= (op == L_OUT) ? 2'd2 : (op == L_IN) ? 2'd1 : 2'd0; gap_o <= 3'd7;
			ret <= P_CNT0; step_out;
		end
		else if (op == L_IN && (!fq_e || p_stb)) st <= P_IN_WR;
		else st <= P_DONE;
	end
	P_IN_WR: st <= P_REL;              // (the queue drains below)
	P_DONE: begin
		gap_o <= 0;
		if (op == L_OUT && s_ok && s_hold != 5'd0) begin
			s_good <= s_good + 1'd1;
			if (s_good == 6'd63 && s_hold > s_min) s_hold <= s_hold - 1'd1;
		end
		if (c_op) begin
			// (0.53) register 7's step done: the page now clean (sent) or let go
			c_op <= 0;
			if (op == L_OUT) begin
				n_out <= n_out + 1'd1;
				t_wd <= (cmd == 2'd2) ? t_q & ~(64'hFFFF << (way*16)) : t_q & ~(64'd1 << (way*16 + 14));
				t_we <= 1;
			end
			cmd <= 0;
			st <= P_IDLE;
		end
		else if (op == L_OUT) begin
			// the old page is out: now fetch the new one into its place
			n_out <= n_out + 1'd1; tries <= 0;
			op <= L_IN; op_pg <= vpage; ad_o <= {2'b00, vpage}; mode_o <= 2'd1; gap_o <= 3'd7;
			ret <= P_CNT0; step_out;
		end
		else if (op == L_IN) begin
			n_in <= n_in + 1'd1;
			t_wd <= (t_q & ~(64'hFFFF << (way*16))) | ({48'd0, 1'b1, c_we, vpage} << (way*16));
			t_we <= 1;
			lru[t_a] <= touch2(lru_q, way);
			tlb_v <= 1; tlb_pg <= vpage; tlb_ph <= op_ph; tlb_d <= c_we;
			st <= P_IDLE;
		end
		else st <= P_IDLE;
	end
	default: st <= P_IDLE;
	endcase

	// the pushed page's words into the SRAM, as they come
	if (st == P_IN || st == P_REP || st == P_REP_T || st == P_STEP || st == P_WAIT || st == P_IN_WR || st == P_REL)
		if (op == L_IN && !fq_e && !p_stb && !pa && st != P_DONE) begin
			p_d <= fq[fq_r[3:0]]; p_wa <= wi_w; p_we <= 1; p_stb <= 1;
			fq_r <= fq_r + 1'd1; wi_w <= wi_w + 1'd1;
		end
	if (st == P_CNT1) wi_w <= 0;
end

// ------------------------------------------------------------------ reads
always @(*) case (r_a)
	3'd0: r_q = {26'd0, 1'b1, 1'b1, failed, st != P_IDLE || cmd != 2'd0, on, ready};   // [4]: register 7 is here (0.53)
	3'd1: r_q = {on, 22'd0, {1'b0, set_mask} + 9'd1};
	3'd2: r_q = {10'd0, s_ok, s_hold, 5'd0, store64};
	3'd3: r_q = n_in;
	3'd7: r_q = {16'd0, bell_q};
	3'd4: r_q = n_out;
	3'd5: r_q = n_bad;
	default: r_q = n_held;     // 6
endcase

endmodule
