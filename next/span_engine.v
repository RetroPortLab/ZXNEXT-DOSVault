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
// COUNT bit 16 (0.29) is the depth mode: 16-bit pixels, each S's whole part
// (*dest16++ = s >> 16; s += sstep), with no texture read: Quake's z-buffer.
// Read (any): [31:16] "SP", [9] the depth mode is there (0.29), [8] busy (a run waits or is being drawn), [4:0]
// room in the queue.  A COUNT write with no room waits until there is.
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

	input             wr,
	input       [2:0] ra,
	input      [31:0] wd,
	output     [31:0] status,
	output            full,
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

// ---- the registers, and the queue
reg [21:0] r_dest = 0, r_tex = 0;
reg [11:0] r_width = 0;
reg [31:0] r_s = 0, r_t = 0, r_ss = 0, r_ts = 0;

localparam QW = 1 + 22 + 22 + 12 + 32 * 4 + 9;
(* ram_style = "distributed" *) reg [QW-1:0] q [0:15];
reg  [4:0] q_wp = 0, q_rp = 0;
wire [4:0] q_n = q_wp - q_rp;
assign full = (q_n == 5'd16);
wire push = wr && ra == 3'd7 && !full && wd[8:0] != 9'd0;

always @(posedge clk) begin
	if (wr) case (ra)
		3'd0: r_dest  <= wd[21:0];
		3'd1: r_tex   <= wd[21:0];
		3'd2: r_width <= wd[11:0];
		3'd3: r_s     <= wd;
		3'd4: r_t     <= wd;
		3'd5: r_ss    <= wd;
		3'd6: r_ts    <= wd;
		3'd7: if (!full) r_dest <= r_dest + (wd[16] ? {wd[8:0], 1'b0} : {1'b0, wd[8:0]});
	endcase
	if (push) begin
		q[q_wp[3:0]] <= {wd[16], r_dest, r_tex, r_width, r_s, r_t, r_ss, r_ts, wd[8:0]};
		q_wp <= q_wp + 1'd1;
	end
	if (rst) q_wp <= 0;
end
wire [QW-1:0] q_out = q[q_rp[3:0]];

// ---- drawing
localparam S_IDLE = 3'd0, S_GROUP = 3'd1, S_ADDR = 3'd2, S_ISSUE = 3'd3, S_WAIT = 3'd4, S_WRITE = 3'd5, S_ZFILL = 3'd6;
reg  [2:0] st = S_IDLE;
reg [21:0] c_dest = 0, c_tex = 0;
reg [11:0] c_width = 0;
reg [31:0] c_s = 0, c_t = 0, c_ss = 0, c_ts = 0;
reg  [8:0] c_n = 0;
reg        c_z = 0;                   // the depth mode

reg  [2:0] g_k = 0;                   // pixels in this word: 1 to 4
reg  [1:0] g_lane = 0;                // the first one's byte in the word
reg  [2:0] g_iss = 0, g_ret = 0;
reg  [3:0] g_hi = 0;                  // each read's byte: the halfword's high one
reg [31:0] g_d = 0;
reg  [3:0] g_be = 0;
reg [21:0] row = 0;                   // (t >> 16) * width

wire [2:0] room = 3'd4 - {1'b0, c_dest[1:0]};
wire [31:0] zs1 = c_s + c_ss;
wire [2:0] g_k_new = (c_n < {6'd0, room}) ? c_n[2:0] : room;

assign busy   = (q_n != 0) || (st != S_IDLE);
assign status = {16'h5350, 6'd0, 1'b1, busy, 3'd0, 5'd16 - q_n};    // [9]: the depth mode is there (0.29)

// the returning texels
wire [1:0] ret_lane = g_lane + g_ret[1:0];
wire [7:0] texel = g_hi[g_ret[1:0]] ? e_q[15:8] : e_q[7:0];

always @(posedge clk) begin
	if (e_rv && st != S_IDLE) begin
		case (ret_lane)
			2'd0: g_d[7:0]   <= texel;
			2'd1: g_d[15:8]  <= texel;
			2'd2: g_d[23:16] <= texel;
			2'd3: g_d[31:24] <= texel;
		endcase
		g_ret <= g_ret + 1'd1;
	end

	case (st)
		S_IDLE: if (q_n != 0) begin
			{c_z, c_dest, c_tex, c_width, c_s, c_t, c_ss, c_ts, c_n} <= q_out;
			q_rp <= q_rp + 1'd1;
			st   <= S_GROUP;
		end
		S_GROUP: if (c_n == 0) st <= S_IDLE;
		else if (c_z) begin
			g_k <= (!c_dest[1] && c_n != 9'd1) ? 3'd2 : 3'd1;
			st  <= S_ZFILL;
		end
		else begin
			g_k    <= g_k_new;
			g_lane <= c_dest[1:0];
			g_iss  <= 0;
			g_ret  <= 0;
			g_be   <= 4'd0;
			st     <= S_ADDR;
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
		S_ADDR: begin
			row <= c_t[27:16] * c_width;
			st  <= S_ISSUE;
		end
		S_ISSUE: begin
			if (!e_stb) begin
				e_stb  <= 1;
				e_we   <= 0;
				e_addr <= c_tex + {6'd0, c_s[31:16]} + row;
			end
			else if (e_take) begin
				e_stb <= 0;
				g_hi[g_iss[1:0]] <= e_addr[0];
				g_be[g_lane + g_iss[1:0]] <= 1'b1;
				c_s   <= c_s + c_ss;
				c_t   <= c_t + c_ts;
				g_iss <= g_iss + 1'd1;
				st    <= (g_iss + 1'd1 == g_k) ? S_WAIT : S_ADDR;
			end
		end
		S_WAIT: if (g_ret == g_k) begin
			e_stb  <= 1;
			e_we   <= 1;
			e_addr <= c_dest;
			e_be   <= g_be;
			e_d    <= g_d;
			st     <= S_WRITE;
		end
		S_WRITE: if (e_take) begin
			e_stb  <= 0;
			c_dest <= c_dest + (c_z ? {g_k, 1'b0} : {1'b0, g_k});
			c_n    <= c_n - g_k;
			st     <= S_GROUP;
		end
		default: st <= S_IDLE;
	endcase

	if (rst) begin st <= S_IDLE; q_rp <= 0; e_stb <= 0; end
end

endmodule
