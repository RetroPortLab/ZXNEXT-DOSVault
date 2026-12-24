// NEXTDOSVAULT: the span engine (v0.26).  It draws a run of texture-mapped
// pixels into the SRAM while the game CPU goes on: for each pixel
//
//     *dest++ = tex[(s >> 16) + (t >> 16) * width];   s += sstep;  t += tstep;
//
// which is the inner loop of Quake's span drawing (and of most span and
// column drawers, with the right steps).  The game writes the registers, and
// writing COUNT queues the run (16 can wait); DEST then moves on by COUNT, so
// the next run of a line needs no new DEST.  Everything is on clk_mem.
//
// Registers (0xF000_0000, 32 bits each, write):
//   0x00 DEST   byte address in the SRAM          0x10 T      16.16
//   0x04 TEX    byte address of the texture       0x14 SSTEP  16.16
//   0x08 WIDTH  the texture's line, bytes         0x18 TSTEP  16.16
//   0x0C S      16.16                             0x1C COUNT  pixels (1-511): queues the run
//
//   (0.36, for the Doom family's columns and floors)
//   0x20 CMAP   byte address of a 256-byte colour map: each texel goes through it (0: none)
//   0x24 MASK   [15:0] the mask of S's whole part, [27:16] T's (both all ones at the start)
//   0x28 STRIDE 0: the pixels go along (as before); else the bytes from one pixel to the
//               next, one byte written each (a column down the screen)
//   so a pixel is  p = tex[((s >> 16) & smask) + ((t >> 16) & tmask) * width];
//                  if (CMAP) p = cmap[p];  *dest = p;  dest += STRIDE ? STRIDE : 1
//
//   (0.47, for polygon renderers with a z-buffer: Fade to Black)
//   0x2C ZDEST  byte address of the first pixel's depth (16 bits each, at 2 x the
//               pixel's offset from an 8-byte aligned buffer: ZDEST[2:0] = DEST[1:0] x 2)
//   0x30 Z      16.16: the first pixel's depth (bigger is nearer)
//   0x34 ZSTEP  16.16
//   COUNT bit 17: the depth test: a pixel is drawn, and its depth written, only
//   where Z's whole part is above the buffer's; ZDEST then moves on by 2 x COUNT.
//   COUNT bit 18: texels 0 are not drawn (seen through), before CMAP; (0.54) without
//   the depth test too (status bit 13 says so).
//   Status bit 11: these are there.
//
//   (0.73, for Magic Carpet's land)
//   0x90 SHADE  8.16: the first pixel's light    0x94 SHSTEP its step a pixel (24 bits each)
//   COUNT bit 19: the colour map is a table of 256-byte rows, a light each, and every
//   pixel goes through its own light's row:  p = cmap[light * 256 + p]
//   (CMAP must not be 0).  Status bit 15: this is there.
//
// (0.73) All register writes go through a queue of 256, in order, so the CPU
// need not wait for the triangle unit: a write waits only while that is full.
// Status bit 14 then says that it is more than half full.
//
// COUNT bit 16 (0.29) is the depth mode: 16-bit pixels, each S's whole part
// (*dest16++ = s >> 16; s += sstep), with no texture read: Quake's z-buffer.
// Read (any): [31:16] "SP", [10] CMAP, MASK and STRIDE are there (0.36), [9] the depth mode is there (0.29), [8] busy (a run waits or is being drawn), (0.54) [13] COUNT bit 18 works without bit 17, [14] the triangle unit works ((0.73) the write queue is over half full), [4:0]
// room for runs.
//
// The pixels go out a 32-bit word at a time (one to four bytes of it), the
// texels come in a byte at a time, through sram_arb's fourth port, which
// waits behind the CPU's own.  The CPU's data cache does not see these
// writes: a game flushes it (ng_cache_flush) once the engine is idle, before
// it reads what the engine drew.
//
// GPL-3.0

module span_engine
(
	input             clk,
	input             rst,

	input             c_wr,
	input       [5:0] c_ra,          // (0.51: 6 bits, the triangle unit's registers are 16-35)
	input      [31:0] c_wd,
	output     [31:0] status,
	output            c_full,
	output            busy,

	// sram_arb's engine port
	output reg        e_stb = 0,
	output reg        e_we = 0,
	output reg [21:0] e_addr = 0,
	output reg  [3:0] e_be = 0,
	output reg [31:0] e_d = 0,
	input             e_take,        // the request was taken (a write is then done for us)
	input             e_rv,          // a read's halfword is back (in order)
	input      [15:0] e_q
);

// ---- (0.73) the CPU's writes, queued: 32 bits and 4 of the register's number in
// half a block RAM, the number's other 2 bits beside it
(* ram_style = "block" *)       reg [35:0] wq_a [0:255];
(* ram_style = "distributed" *) reg  [1:0] wq_b [0:255];
reg  [8:0] wq_w = 0, wq_r = 0;
reg [35:0] wq_qa = 0;
reg  [1:0] wq_qb = 0;
reg        wr_v = 0;                  // wq_qa and wq_qb hold a write
wire [8:0] wq_n = wq_w - wq_r;
wire       full;                      // the engine can't take the write shown
wire       wr = wr_v && !full;
wire [5:0] ra = {wq_qb, wq_qa[35:32]};
wire [31:0] wd = wq_qa[31:0];
wire       wq_get = (wq_n != 9'd0) && (!wr_v || wr);
wire       wq_ne = (wq_n != 9'd0) || wr_v;
assign c_full = wq_n[8];
always @(posedge clk) begin
	if (c_wr && !c_full) begin
		wq_a[wq_w[7:0]] <= {c_ra[3:0], c_wd};
		wq_w <= wq_w + 1'd1;
	end
	if (wq_get) begin
		wq_qa <= wq_a[wq_r[7:0]];
		wq_r  <= wq_r + 1'd1;
	end
	if (rst) begin wq_w <= 0; wq_r <= 0; end
end
always @(posedge clk) begin
	if (c_wr && !c_full) wq_b[wq_w[7:0]] <= c_ra[5:4];
	if (wq_get) wq_qb <= wq_b[wq_r[7:0]];
	if (wq_get) wr_v <= 1;
	else if (wr) wr_v <= 0;
	if (rst) wr_v <= 0;
end

// ---- the registers, and the queue of runs
reg [21:0] r_dest = 0, r_tex = 0;
reg [11:0] r_width = 0;
reg [31:0] r_s = 0, r_t = 0, r_ss = 0, r_ts = 0;
reg [21:0] r_cm = 0;
reg [15:0] r_sm = 16'hFFFF;
reg [11:0] r_tm = 12'hFFF, r_stride = 0;
reg [21:0] r_zd = 0;                  // (0.47)
reg [31:0] r_z = 0, r_zs = 0;

reg [23:0] r_sh = 0, r_shs = 0;       // (0.73)

localparam QW = 1 + 24 + 24 + 22 + 32 + 32 + 2 + 22 + 16 + 12 + 12 + 1 + 22 + 22 + 12 + 32 * 4 + 9;
(* ram_style = "distributed" *) reg [QW-1:0] q [0:15];
reg  [4:0] q_wp = 0, q_rp = 0;
wire [4:0] q_n = q_wp - q_rp;
wire qfull = (q_n == 5'd16);
wire gen_busy;                        // (0.51) the triangle unit is making runs
wire gpush;
wire [QW-1:0] g_entry;
// a write waits: COUNT while the queue is full, any while the triangle unit works
assign full = gen_busy || (ra == 6'd7 && qfull);
wire push = wr && ra == 6'd7 && !qfull && wd[8:0] != 9'd0;
wire [21:0] run_len = wd[16] ? {12'd0, wd[8:0], 1'b0} : (r_stride != 0) ? wd[8:0] * r_stride : {13'd0, wd[8:0]};

always @(posedge clk) begin
	if (wr) case (ra)
		6'd0: r_dest  <= wd[21:0];
		6'd1: r_tex   <= wd[21:0];
		6'd2: r_width <= wd[11:0];
		6'd3: r_s     <= wd;
		6'd4: r_t     <= wd;
		6'd5: r_ss    <= wd;
		6'd6: r_ts    <= wd;
		6'd7: if (!qfull) r_dest <= r_dest + run_len;
		6'd8: r_cm    <= wd[21:0];
		6'd9: begin r_sm <= wd[15:0]; r_tm <= wd[27:16]; end
		6'd10: r_stride <= wd[11:0];
		6'd11: r_zd   <= wd[21:0];
		6'd12: r_z    <= wd;
		6'd13: r_zs   <= wd;
		6'd36: r_sh   <= wd[23:0];
		6'd37: r_shs  <= wd[23:0];
		default: ;
	endcase
	if (push && wd[17]) r_zd <= r_zd + {12'd0, wd[8:0], 1'b0};
	if (push) begin
		q[q_wp[3:0]] <= {wd[19], r_sh, r_shs, r_zd, r_z, r_zs, wd[18:17], r_cm, r_sm, r_tm, r_stride, wd[16], r_dest, r_tex, r_width, r_s, r_t, r_ss, r_ts, wd[8:0]};
		q_wp <= q_wp + 1'd1;
	end
	else if (gpush) begin
		q[q_wp[3:0]] <= g_entry;
		q_wp <= q_wp + 1'd1;
	end
	if (rst) begin q_wp <= 0; r_cm <= 0; r_sm <= 16'hFFFF; r_tm <= 12'hFFF; r_stride <= 0; end
end
wire [QW-1:0] q_out = q[q_rp[3:0]];

// ---- drawing
localparam S_IDLE = 4'd0, S_GROUP = 4'd1, S_ISSUE = 4'd3, S_WAIT = 4'd4, S_WRITE = 4'd5, S_ZFILL = 4'd6,
           S_BYTE = 4'd8, S_BWRITE = 4'd9;
localparam S_WR = 4'd12;
reg  [3:0] st = S_IDLE;
reg [21:0] c_zd = 0;                  // (0.47) the depth test
reg [31:0] c_zz = 0, c_zs = 0, z_acc = 0;
reg        c_zt = 0, c_k0 = 0;
reg [15:0] z_new [0:3];               // by lane: the depths this group would write
reg  [3:0] z_ok = 0;                  // by lane: nearer than the buffer
reg  [3:0] t_nz = 0;                  // by lane: the texel is not 0
reg [21:0] c_cm = 0;                  // (0.36)
reg [15:0] c_sm = 0;
reg [11:0] c_tm = 0, c_stride = 0;
reg        g_cmp = 0;                 // the texels went through the colour map
reg [21:0] b_addr = 0;                // a column's next byte
reg [21:0] c_dest = 0, c_tex = 0;
reg [11:0] c_width = 0;
reg [31:0] c_s = 0, c_t = 0, c_ss = 0, c_ts = 0;
reg  [8:0] c_n = 0;
reg        c_z = 0;                   // the depth mode
reg        c_lt = 0;                  // (0.73) a light a pixel: now, and its step
reg [23:0] c_sh = 0, c_shs = 0;

reg  [2:0] g_k = 0;                   // pixels in this word: 1 to 4
reg  [1:0] g_lane = 0;                // the first one's byte in the word
reg  [2:0] g_iss = 0, g_ret = 0;
reg [31:0] g_d = 0;
reg  [3:0] g_be = 0;

wire [2:0] room = 3'd4 - {1'b0, c_dest[1:0]};
wire [31:0] zs1 = c_s + c_ss;
wire [2:0] g_k_new = (c_n < {6'd0, room}) ? c_n[2:0] : room;
wire [2:0] g_k_col = (c_n < 9'd4) ? c_n[2:0] : 3'd4;     // a column: up to 4 pixels, each its own word
wire [7:0] out_byte = g_iss[1:0] == 2'd0 ? g_d[7:0] : g_iss[1:0] == 2'd1 ? g_d[15:8] : g_iss[1:0] == 2'd2 ? g_d[23:16] : g_d[31:24];

assign busy   = wq_ne || (q_n != 0) || (st != S_IDLE) || gen_busy;
assign status = {16'h5350, 1'b1, wq_n[8] | wq_n[7], 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, busy, 3'd0, 5'd16 - q_n};    // (0.54) [13]: texels 0 left out without the depth test too, [14] the write queue over half full, [15] a light a pixel (0.73)    // [11]: the depth test (0.47)    // [9]: the depth mode is there (0.29), [10] CMAP/MASK/STRIDE (0.36)

// a step times the group's pixels (1 to 4), without a multiplier
function [31:0] times_k(input [31:0] v);
	case (g_k)
		3'd1: times_k = v;
		3'd2: times_k = {v[30:0], 1'b0};
		3'd3: times_k = v + {v[30:0], 1'b0};
		default: times_k = {v[29:0], 2'b00};
	endcase
endfunction

// ---- (0.52) a group's reads: depths (Z), texels (T), colour-map bytes (C).
// They go to the SRAM back to back: the next one's address is made while the
// last waits to be taken (a stage for T's multiply, then the address).  A
// texel or map byte in the same halfword as the read before it is not read
// again: its lane takes that read's halfword.
localparam PH_Z = 2'd0, PH_T = 2'd1, PH_C = 2'd2;
reg  [1:0] ph = PH_T;
reg [31:0] pa_s = 0, pa_t = 0;        // stage A: lane pa_j's S and T (Z: its depth in pa_s)
reg  [2:0] pa_j = 0;
reg [15:0] pb_s = 0;                  // stage B: S's whole part, masked (Z: the depth; C: the light)
reg [21:0] pb_row = 0;                // T's row x WIDTH
reg  [2:0] pb_j = 0;
reg        pb_v = 0;
reg  [1:0] lane_rd [0:3];             // by lane (from the group's first): its read
reg  [3:0] lane_hi = 0;               // and the byte of it
reg  [3:0] lane_wait = 0;             // a lane whose read is not back yet
reg [20:0] last_ha = 0;               // the last read's halfword address
reg        last_v = 0;
reg  [2:0] z_iss = 0, z_ret = 0;     // the group's depth reads: sent, back (they come back first)
reg  [3:0] w_m = 0;                   // the pixels written
reg  [2:0] w_todo = 0;                // the writes still to send: [0] pixels, [1] depths 0-1, [2] 2-3
reg [15:0] last_q = 0;                // the last read back
wire [1:0] pbl = g_lane + pb_j[1:0];
wire [7:0] cbyte = pbl == 2'd0 ? g_d[7:0] : pbl == 2'd1 ? g_d[15:8] : pbl == 2'd2 ? g_d[23:16] : g_d[31:24];
wire [21:0] pc_addr = (ph == PH_Z) ? c_zd + {16'd0, pb_j, 1'b0}
                    : (ph == PH_T) ? c_tex + {6'd0, pb_s} + pb_row
                    : c_cm + {6'd0, pb_s[7:0], cbyte};
wire       pc_same = (ph != PH_Z) && last_v && pc_addr[21:1] == last_ha;
wire       slot = !e_stb || e_take;
wire       pc_take = pb_v && (pc_same || slot);
wire       pb_load = (!pb_v || pc_take) && pa_j != g_k;
wire       rd_sent = pa_j == g_k && !pb_v;
wire       rd_done = rd_sent && g_ret == g_iss && z_ret == z_iss && !e_stb;
wire       t_rv = e_rv && z_ret == z_iss;      // a texel or map byte is back
wire [1:0] g_iss1 = g_iss[1:0] - 1'd1;
// the reused read is back already (now, or before)
wire       pc_back_now = t_rv && (g_ret + 1'd1 == g_iss);
wire       pc_back = (g_ret == g_iss) || pc_back_now;
wire [15:0] pc_q = (g_ret == g_iss) ? last_q : e_q;

// a lane's read is back: q its halfword
task lane_in(input [1:0] j, input [15:0] q, input hi);
	reg [1:0] ln;
	reg [7:0] b;
	begin
		ln = g_lane + j;
		b  = hi ? q[15:8] : q[7:0];
		if (ph == PH_T) t_nz[ln] <= b != 8'd0;
		case (ln)
			2'd0: g_d[7:0]   <= b;
			2'd1: g_d[15:8]  <= b;
			2'd2: g_d[23:16] <= b;
			2'd3: g_d[31:24] <= b;
		endcase
	end
endtask

// start a group's reads: phase p
task rd_start(input [1:0] p);
	begin
		ph     <= p;
		pa_j   <= 0;
		pb_v   <= 0;
		g_iss  <= 0;
		g_ret  <= 0;
		last_v <= 0;
		lane_wait <= 0;
	end
endtask

integer j;
always @(posedge clk) begin
	// the reads: back, in order
	if (e_rv && st != S_IDLE && z_ret != z_iss) begin
		z_ok[g_lane + z_ret[1:0]] <= z_new[g_lane + z_ret[1:0]] > e_q;
		z_ret <= z_ret + 1'd1;
	end
	else if (e_rv && st != S_IDLE) begin
		last_q <= e_q;
		g_ret  <= g_ret + 1'd1;
		for (j = 0; j < 4; j = j + 1)
			if (lane_wait[j] && lane_rd[j] == g_ret[1:0]) begin
				lane_in(j, e_q, lane_hi[j]);
				lane_wait[j] <= 1'b0;
			end
	end

	// the reads: stage A to B (T's multiply), and B's address out (or a read shared)
	if (st == S_ISSUE) begin
		if (pb_load) begin
			pb_j   <= pa_j;
			pb_v   <= 1;
			pb_s   <= (ph == PH_T) ? pa_s[31:16] & c_sm : (ph == PH_C) ? {8'd0, c_lt ? pa_s[23:16] : 8'd0} : pa_s[31:16];
			pb_row <= (pa_t[27:16] & c_tm) * c_width;
			pa_j   <= pa_j + 1'd1;
			if (ph == PH_Z) begin
				pa_s <= pa_s + c_zs;
				z_new[g_lane + pa_j[1:0]] <= pa_s[31:16];
			end
			else if (ph == PH_T) begin
				pa_s <= pa_s + c_ss;
				pa_t <= pa_t + c_ts;
				g_be[g_lane + pa_j[1:0]] <= 1'b1;
			end
			else pa_s <= pa_s + {8'd0, c_shs};
		end
		else if (pc_take) pb_v <= 0;
		if (pc_take) begin
			if (ph != PH_Z) lane_hi[pb_j[1:0]] <= pc_addr[0];
			if (pc_same) begin
				lane_rd[pb_j[1:0]] <= g_iss1;
				if (pc_back) lane_in(pb_j[1:0], pc_q, pc_addr[0]);
				else lane_wait[pb_j[1:0]] <= 1'b1;
			end
			else if (ph == PH_Z) begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= pc_addr;
				z_iss  <= z_iss + 1'd1;
			end
			else begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= pc_addr;
				lane_rd[pb_j[1:0]] <= g_iss[1:0];
				lane_wait[pb_j[1:0]] <= 1'b1;
				g_iss  <= g_iss + 1'd1;
				last_ha <= pc_addr[21:1];
				last_v <= 1;
			end
		end
		if (e_take && !(pc_take && !pc_same)) e_stb <= 0;
	end

	case (st)
		S_IDLE: if (q_n != 0) begin
			{c_lt, c_sh, c_shs, c_zd, c_zz, c_zs, c_k0, c_zt, c_cm, c_sm, c_tm, c_stride, c_z, c_dest, c_tex, c_width, c_s, c_t, c_ss, c_ts, c_n} <= q_out;
			q_rp <= q_rp + 1'd1;
			st   <= S_GROUP;
		end
		S_GROUP: if (c_n == 0) st <= S_IDLE;
		else if (c_z) begin
			g_k <= (!c_dest[1] && c_n != 9'd1) ? 3'd2 : 3'd1;
			st  <= S_ZFILL;
		end
		else begin
			g_k    <= (c_stride != 0) ? g_k_col : g_k_new;
			g_lane <= (c_stride != 0) ? 2'd0 : c_dest[1:0];
			g_be   <= 4'd0;
			g_cmp  <= 0;
			z_ok   <= 4'd0;
			t_nz   <= 4'd0;
			rd_start(c_zt ? PH_Z : PH_T);
			z_iss  <= 0;
			z_ret  <= 0;
			pa_s   <= c_zt ? c_zz : c_s;
			pa_t   <= c_t;
			st     <= S_ISSUE;
		end
		S_ISSUE: if (ph == PH_Z && rd_sent) begin
			// the texels follow the depths at once (their answer is needed only for the writes)
			z_acc <= pa_s;
			rd_start(PH_T);
			pa_s  <= c_s;
			pa_t  <= c_t;
		end
		else if (rd_done) begin
			if (ph == PH_T) begin
				c_s <= pa_s;
				c_t <= pa_t;
			end
			else c_sh <= pa_s[23:0];
			st <= S_WAIT;
		end
		S_WAIT: begin
			if (c_cm != 0 && !g_cmp && (c_lt || !c_zt || (g_be & z_ok) != 4'd0)) begin
				// (0.36) each texel through the colour map
				g_cmp <= 1;
				rd_start(PH_C);
				pa_s  <= {8'd0, c_sh};
				st    <= S_ISSUE;
			end
			else if (c_stride != 0) begin
				g_iss  <= 0;
				b_addr <= c_dest;
				st     <= S_BYTE;
			end
			else begin
				// the pixels, then (with the depth test) their depths: sent one after another
				// ((0.54) texels 0 are left out without the depth test too)
				w_m    <= c_zt ? (g_be & z_ok & (c_k0 ? t_nz : 4'b1111)) : (g_be & (c_k0 ? t_nz : 4'b1111));
				w_todo <= c_zt ? {|(g_be & z_ok & (c_k0 ? t_nz : 4'b1111) & 4'b1100), |(g_be & z_ok & (c_k0 ? t_nz : 4'b1111) & 4'b0011),
				                  |(g_be & z_ok & (c_k0 ? t_nz : 4'b1111))} : {2'b00, |(g_be & (c_k0 ? t_nz : 4'b1111))};
				st     <= S_WR;
			end
		end
		S_WR: begin
			if (!e_stb || e_take) begin
				if (w_todo[0]) begin
					e_stb  <= 1;
					e_we   <= 1;
					e_addr <= c_dest;
					e_be   <= w_m;
					e_d    <= g_d;
					w_todo[0] <= 1'b0;
				end
				else if (w_todo[1]) begin
					e_stb  <= 1;
					e_we   <= 1;
					e_addr <= {c_zd[21:3], 3'd0};
					e_be   <= {{2{w_m[1]}}, {2{w_m[0]}}};
					e_d    <= {z_new[1], z_new[0]};
					w_todo[1] <= 1'b0;
				end
				else if (w_todo[2]) begin
					e_stb  <= 1;
					e_we   <= 1;
					e_addr <= {c_zd[21:3], 3'd4};
					e_be   <= {{2{w_m[3]}}, {2{w_m[2]}}};
					e_d    <= {z_new[3], z_new[2]};
					w_todo[2] <= 1'b0;
				end
				else begin
					e_stb  <= 0;
					c_dest <= c_dest + {19'd0, g_k};
					c_n    <= c_n - {6'd0, g_k};
					if (c_zt) begin
						c_zd <= c_zd + {18'd0, g_k, 1'b0};
						c_zz <= z_acc;
					end
					st <= S_GROUP;
				end
			end
		end
		S_ZFILL: begin
			// one or two 16-bit pixels: this word's
			e_stb  <= 1;
			e_we   <= 1;
			e_addr <= c_dest;
			if (g_k == 3'd2) begin
				e_be  <= 4'b1111;
				e_d   <= {zs1[31:16], c_s[31:16]};
				c_s   <= zs1 + c_ss;
			end
			else begin
				e_be  <= c_dest[1] ? 4'b1100 : 4'b0011;
				e_d   <= {c_s[31:16], c_s[31:16]};
				c_s   <= zs1;
			end
			st <= S_WRITE;
		end
		S_BYTE: begin
			// a column's pixels: one byte each, STRIDE apart
			e_stb  <= 1;
			e_we   <= 1;
			e_addr <= b_addr;
			e_be   <= 4'b0001 << b_addr[1:0];
			e_d    <= {4{out_byte}};
			st     <= S_BWRITE;
		end
		S_BWRITE: if (e_take) begin
			e_stb  <= 0;
			b_addr <= b_addr + {10'd0, c_stride};
			g_iss  <= g_iss + 1'd1;
			if (g_iss + 1'd1 == g_k) begin
				c_dest <= b_addr + {10'd0, c_stride};
				c_n    <= c_n - g_k;
				st     <= S_GROUP;
			end
			else st <= S_BYTE;
		end
		S_WRITE: if (e_take) begin
			// (the depth mode's words)
			e_stb  <= 0;
			c_dest <= c_dest + {18'd0, g_k, 1'b0};
			c_n    <= c_n - {6'd0, g_k};
			st     <= S_GROUP;
		end
		default: st <= S_IDLE;
	endcase

	if (rst) begin st <= S_IDLE; q_rp <= 0; e_stb <= 0; end
end

// ---- (0.51) the triangle unit: a triangle's rows (a trapezoid: two straight
// edges), each made into runs with the depth test and put in the queue, as if
// the CPU had written them.
//
//   16 XL  the left edge's x on the first row, 16.16, less a half (the first
//          pixel is ceil(XL))        17 DXL  its step a row
//   18 XR  the right edge, the same (the run ends before ceil(XR))  19 DXR
//   20 ZR  depth (24.8, bigger is nearer) at the centre of pixel CX0 of the first row
//   21 ZY  its step a row            22 ZX  its step a pixel
//   23 SR  S at pixel CX0 of the first row, 24 SY its step a row (SSTEP a pixel)
//   25 TR, 26 TY: T the same (TSTEP a pixel)
//   27 CLIP [8:0] CX0, the first pixel drawn, [24:16] CX1, the end (one after the last)
//   28 FB   the picture's byte address (320 a row)   29 ZB the depths' (2 x 320 a row,
//           8-byte aligned, as is FB; ZDEST then follows from them)
//   30 GO   [8:0] the first row, [24:16] rows: starts.  [31] the depth test,
//           [30] texels 0 not drawn (as COUNT's bits 17 and 18), [28] textured,
//           [29] fogged, [26:25] the textured runs' length: 16 << n pixels
//   31 FR  fog (20.12) at pixel CX0 of the first row, 32 FY a row, 33 FX a pixel
//   34 UVMAX [15:0] the texture's last column, [31:16] its last row
//   35 FOGB  the colour table of fog step 0 (step f's is 2048 x f further; 0: none)
// Plain and shaded: the texel at S, T (16.16; a colour table), each linear.
// Textured: S and T are u/w and v/w (scaled as the depth: u = S x 2^24 / Z, in
// 16.16, kept in the texture), worked out at both ends of each run of 16 << n
// pixels, and stepped between them; the run's colour table is the fog step's
// at its start.
// TEX, WIDTH, CMAP (plain/shaded), MASK, SSTEP and TSTEP are used as they are.
// Any write waits while the unit works (status bit 12: the unit is there).
reg [31:0] t_xl = 0, t_dxl = 0, t_xr = 0, t_dxr = 0;
reg [31:0] t_zr = 0, t_zy = 0, t_zx = 0, t_sr = 0, t_sy = 0, t_tr = 0, t_ty = 0;
reg [31:0] t_fr = 0, t_fy = 0, t_fx = 0;
reg [15:0] t_umax = 0, t_vmax = 0;
reg [21:0] t_fogb = 0;
reg  [8:0] t_cx0 = 0, t_cx1 = 0;
reg [21:0] t_fb = 0, t_zb = 0;
reg  [8:0] t_rows = 0;
reg [16:0] t_row = 0;                 // the row's first pixel: y x 320
reg        t_zt = 0, t_k0 = 0, t_tx = 0, t_fg = 0;
reg  [1:0] t_ln = 0;                  // textured runs: 16 << t_ln pixels
localparam G_IDLE = 4'd0, G_ROW = 4'd1, G_MUL = 4'd2, G_PUSH = 4'd3, G_STEP = 4'd4,
           G_U0 = 4'd5, G_V0 = 4'd6, G_CH = 4'd7, G_CMUL = 4'd8, G_U1 = 4'd9, G_V1 = 4'd10,
           G_SU = 4'd11, G_SV = 4'd12, G_TPUSH = 4'd13, G_DIV = 4'd14;
reg  [3:0] gs = G_IDLE, gr_ret = G_IDLE;
reg  [8:0] g_x0 = 0, g_n = 0, g_m = 0;
reg [31:0] g_z = 0, g_s = 0, g_t = 0, g_f = 0, g_dz = 0, g_ds = 0, g_dt = 0, g_df = 0;
assign gen_busy = (gs != G_IDLE);

// a textured row's runs: where the run is (tc_x, tc_left to go), its ends' values
reg  [8:0] tc_x = 0, tc_left = 0;
reg  [6:0] tc_m = 0;                   // this run's pixels
reg  [6:0] tc_mm = 0;                  // (the run's pixels, a bit at a time)
reg [31:0] tc_z = 0, tc_u = 0, tc_v = 0, tc_f = 0;            // at the run's start (z, u/w, v/w, fog)
reg [31:0] te_z = 0, te_u = 0, te_v = 0, te_f = 0;            // at its end
reg [31:0] tk_z = 0, tk_u = 0, tk_v = 0, tk_f = 0;            // (the steps, doubled a bit at a time)
reg [31:0] u0 = 0, v0 = 0, u1 = 0, v1 = 0, su = 0, sv = 0; // u, v (16.16) at the ends; the steps

// the divider: u = A x 2^24 / D (kept to 0..MAX), or a step = A / D (signed), 26 bits a clock each
reg        dv_m = 0;                  // the step's kind
reg        dv_neg = 0;
reg [25:0] dv_rem = 0, dv_d = 0, dv_bits = 0, dv_q = 0;
reg  [4:0] dv_n = 0;
reg [31:0] dv_max = 0;
wire [26:0] dv_try = {dv_rem, dv_bits[25]} - {1'b0, dv_d};
wire [31:0] dv_res = dv_m ? (dv_neg ? -{6'd0, dv_q} : {6'd0, dv_q}) : ({6'd0, dv_q} > dv_max ? dv_max : {6'd0, dv_q});

// ceil of the edges, kept to CX0..CX1
wire [31:0] xl_c = t_xl + 32'h0000FFFF, xr_c = t_xr + 32'h0000FFFF;
wire signed [15:0] xl_i = xl_c[31:16], xr_i = xr_c[31:16];
wire signed [15:0] cx0_s = {7'd0, t_cx0}, cx1_s = {7'd0, t_cx1};
wire [8:0] x0c = (xl_i < cx0_s) ? t_cx0 : (xl_i > cx1_s) ? t_cx1 : xl_i[8:0];
wire [8:0] x1c = (xr_i < cx0_s) ? t_cx0 : (xr_i > cx1_s) ? t_cx1 : xr_i[8:0];
wire [6:0] t_len = 7'd16 << t_ln;
wire [3:0] t_sh = 4'd4 + {2'd0, t_ln};
wire       tc_full = ({2'd0, tc_left} >= {4'd0, t_len});
wire [31:0] du_full = $signed(u1 - u0) >>> t_sh, dv_full = $signed(v1 - v0) >>> t_sh;
wire [3:0]  tc_fr = tc_f[15:12];

// start the divider: A x 2^24 / D (a u or v), else A / D (a step)
task div_uv(input [31:0] a, input [31:0] d, input [31:0] mx, input [3:0] ret);
	begin
		dv_m   <= 0;
		dv_max <= mx;
		dv_q   <= 0;
		dv_n   <= 5'd26;
		gr_ret  <= ret;
		if (a[31]) begin                                    // (left of the texture)
			dv_n <= 0; dv_rem <= 0; dv_d <= 26'd1; dv_bits <= 0;
		end
		else if (d[31] || {2'd0, a[31:2]} >= {6'd0, d[25:0]} || d[31:26] != 6'd0) begin   // (past it, or a depth out of range)
			dv_n <= 0; dv_q <= 26'h3FFFFFF; dv_rem <= 0; dv_d <= 26'd1; dv_bits <= 0;
		end
		else begin
			dv_rem  <= a[27:2];
			dv_d    <= d[25:0];
			dv_bits <= {a[1:0], 24'd0};
		end
		gs <= G_DIV;
	end
endtask
task div_step(input [31:0] a, input [6:0] d, input [3:0] ret);
	begin
		dv_m    <= 1;
		dv_neg  <= a[31];
		dv_q    <= 0;
		dv_n    <= 5'd26;
		dv_rem  <= 0;
		dv_d    <= {19'd0, d};
		dv_bits <= a[31] ? (-a) : a;
		gr_ret   <= ret;
		gs      <= G_DIV;
	end
endtask

always @(posedge clk) begin
	if (wr) case (ra)
		6'd16: t_xl  <= wd;
		6'd17: t_dxl <= wd;
		6'd18: t_xr  <= wd;
		6'd19: t_dxr <= wd;
		6'd20: t_zr  <= wd;
		6'd21: t_zy  <= wd;
		6'd22: t_zx  <= wd;
		6'd23: t_sr  <= wd;
		6'd24: t_sy  <= wd;
		6'd25: t_tr  <= wd;
		6'd26: t_ty  <= wd;
		6'd27: begin t_cx0 <= wd[8:0]; t_cx1 <= wd[24:16]; end
		6'd28: t_fb  <= wd[21:0];
		6'd29: t_zb  <= wd[21:0];
		6'd30: if (wd[24:16] != 9'd0) begin
			t_rows <= wd[24:16];
			t_row  <= {wd[8:0], 8'd0} + {2'd0, wd[8:0], 6'd0};
			t_ln   <= wd[26] ? 2'd2 : wd[26:25];   // (3 is taken as 2: runs of 64 at most)
			t_tx   <= wd[28];
			t_fg   <= wd[29];
			t_k0   <= wd[30];
			t_zt   <= wd[31];
			gs     <= G_ROW;
		end
		6'd31: t_fr  <= wd;
		6'd32: t_fy  <= wd;
		6'd33: t_fx  <= wd;
		6'd34: begin t_umax <= wd[15:0]; t_vmax <= wd[31:16]; end
		6'd35: t_fogb <= wd[21:0];
		default: ;
	endcase
	case (gs)
		G_IDLE: ;
		G_ROW: begin
			// the run's ends, and its values at its first pixel: at CX0 + m, m = x0 - CX0
			// (m x the steps, a bit at a time)
			g_x0 <= x0c;
			g_n  <= x1c - x0c;
			g_m  <= x0c - t_cx0;
			g_z  <= t_zr;
			g_s  <= t_sr;
			g_t  <= t_tr;
			g_f  <= t_fr;
			g_dz <= t_zx;
			g_ds <= r_ss;
			g_dt <= r_ts;
			g_df <= t_fx;
			gs   <= (x1c > x0c) ? G_MUL : G_STEP;
		end
		G_MUL: begin
			if (g_m[0]) begin
				g_z <= g_z + g_dz;
				g_s <= g_s + g_ds;
				g_t <= g_t + g_dt;
				g_f <= g_f + g_df;
			end
			g_dz <= {g_dz[30:0], 1'b0};
			g_ds <= {g_ds[30:0], 1'b0};
			g_dt <= {g_dt[30:0], 1'b0};
			g_df <= {g_df[30:0], 1'b0};
			g_m  <= {1'b0, g_m[8:1]};
			if (g_m[8:1] == 8'd0) begin
				if (t_tx) begin
					gs     <= G_U0;
					tc_x    <= g_x0;
					tc_left <= g_n;
				end
				else gs <= G_PUSH;
			end
		end
		G_PUSH: if (!qfull) gs <= G_STEP;
		G_STEP: begin
			t_xl   <= t_xl + t_dxl;
			t_xr   <= t_xr + t_dxr;
			t_zr   <= t_zr + t_zy;
			t_sr   <= t_sr + t_sy;
			t_tr   <= t_tr + t_ty;
			t_fr   <= t_fr + t_fy;
			t_row  <= t_row + 17'd320;
			t_rows <= t_rows - 1'd1;
			gs     <= (t_rows == 9'd1) ? G_IDLE : G_ROW;
		end
		// ---- a textured row: runs of 16 << n pixels, u and v worked out at each end
		G_U0: begin
			tc_z <= g_z; tc_u <= g_s; tc_v <= g_t; tc_f <= g_f;
			div_uv(g_s, g_z, {t_umax, 16'd0}, G_V0);
		end
		G_V0: begin
			u0 <= dv_res;
			div_uv(tc_v, tc_z, {t_vmax, 16'd0}, G_CH);
		end
		G_CH: begin
			if (gr_ret == G_CH) v0 <= dv_res;
			gr_ret <= G_IDLE;
			// the run's end: + the steps x m, a bit at a time
			tc_m  <= tc_full ? t_len : tc_left[6:0];
			tc_mm <= tc_full ? t_len : tc_left[6:0];
			te_z <= tc_z; te_u <= tc_u; te_v <= tc_v; te_f <= tc_f;
			tk_z <= t_zx; tk_u <= r_ss; tk_v <= r_ts; tk_f <= t_fx;
			gs  <= G_CMUL;
		end
		G_CMUL: begin
			if (tc_mm[0]) begin
				te_z <= te_z + tk_z;
				te_u <= te_u + tk_u;
				te_v <= te_v + tk_v;
				te_f <= te_f + tk_f;
			end
			tk_z <= {tk_z[30:0], 1'b0};
			tk_u <= {tk_u[30:0], 1'b0};
			tk_v <= {tk_v[30:0], 1'b0};
			tk_f <= {tk_f[30:0], 1'b0};
			tc_mm <= {1'b0, tc_mm[6:1]};
			if (tc_mm[6:1] == 6'd0) gs <= G_U1;
		end
		G_U1: div_uv(te_u, te_z, {t_umax, 16'd0}, G_V1);
		G_V1: begin
			u1 <= dv_res;
			div_uv(te_v, te_z, {t_vmax, 16'd0}, G_SU);
		end
		G_SU: begin
			v1 <= dv_res;
			if (tc_m == t_len) begin
				su <= du_full;
				// (v1 is set this clock: the full run's v step follows in G_SV)
				gs <= G_SV;
			end
			else div_step(u1 - u0, tc_m, G_SV);
		end
		G_SV: begin
			if (tc_m == t_len) begin
				sv <= dv_full;
				gs <= G_TPUSH;
			end
			else if (gr_ret == G_SV) begin
				su <= dv_res;
				div_step(v1 - v0, tc_m, G_TPUSH);
			end
		end
		G_TPUSH: begin
			if (gr_ret == G_TPUSH) begin
				sv    <= dv_res;
				gr_ret <= G_IDLE;
			end
			else if (!qfull) begin
				// (the run went into the queue this clock: on to the next)
				tc_x    <= tc_x + {2'd0, tc_m};
				tc_left <= tc_left - {2'd0, tc_m};
				tc_z <= te_z; tc_u <= te_u; tc_v <= te_v; tc_f <= te_f;
				u0  <= u1;
				v0  <= v1;
				gs  <= (tc_left == {2'd0, tc_m}) ? G_STEP : G_CH;
			end
		end
		G_DIV: begin
			if (dv_n == 5'd0) gs <= gr_ret;
			else begin
				dv_n    <= dv_n - 1'd1;
				dv_bits <= {dv_bits[24:0], 1'b0};
				if (!dv_try[26]) begin
					dv_rem <= dv_try[25:0];
					dv_q   <= {dv_q[24:0], 1'b1};
				end
				else begin
					dv_rem <= {dv_rem[24:0], dv_bits[25]};
					dv_q   <= {dv_q[24:0], 1'b0};
				end
			end
		end
		default: gs <= G_IDLE;
	endcase
	if (rst) gs <= G_IDLE;
end

wire tpush = (gs == G_TPUSH) && (gr_ret != G_TPUSH) && !qfull;
assign gpush = ((gs == G_PUSH) && !qfull) || tpush;
wire [8:0]  g_px   = t_tx ? tc_x : g_x0;
wire [21:0] g_dest = t_fb + {5'd0, t_row} + {13'd0, g_px};
wire [21:0] g_zd   = t_zb + {4'd0, t_row, 1'b0} + {12'd0, g_px, 1'b0};
wire [21:0] g_cm   = !t_tx ? r_cm : (!t_fg || tc_fr == 4'd0) ? 22'd0 : t_fogb + {7'd0, tc_fr, 11'd0};
assign g_entry = t_tx
	? {49'd0, g_zd, {tc_z[23:0], 8'd0}, {t_zx[23:0], 8'd0}, t_k0, t_zt, g_cm, r_sm, r_tm, 12'd0, 1'b0,
	   g_dest, r_tex, r_width, u0, v0, su, sv, {2'd0, tc_m}}
	: {49'd0, g_zd, {g_z[23:0], 8'd0}, {t_zx[23:0], 8'd0}, t_k0, t_zt, g_cm, r_sm, r_tm, 12'd0, 1'b0,
	   g_dest, r_tex, r_width, g_s, g_t, r_ss, r_ts, g_n};

endmodule
