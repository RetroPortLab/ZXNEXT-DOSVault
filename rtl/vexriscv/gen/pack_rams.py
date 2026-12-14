#!/usr/bin/env python3
"""pack_rams.py in.v out.v: block RAM savings on SpinalHDL's VexRiscv for NEXTDOSVAULT.
- the data cache's four byte memories of each way become one 32-bit memory with byte writes
  (one RAMB36 a way, instead of four RAMB18 with half of each unused)
- the cache tags and the register file go in LUT RAM (they are small)."""
import re, sys
s = open(sys.argv[1]).read()

# the tags and the register file: LUT RAM
s, n1 = re.subn(r'\(\* no_rw_check , ram_style = "block" \*\) (reg \[21:0\] ways_\d_tags )', r'(* no_rw_check , ram_style = "distributed" *) \1', s)
s, n2 = re.subn(r'\(\* no_rw_check , ram_style = "block" \*\) (reg \[31:0\] RegFilePlugin_regFile )', r'(* no_rw_check , ram_style = "distributed" *) \1', s)

# the data cache: one 32-bit memory a way
ways = sorted(set(re.findall(r'reg \[7:0\] ways_(\d)_data_symbol0 ', s)))
for w in ways:
    decl = ''.join('  (* no_rw_check , ram_style = "block" *) reg [7:0] ways_%s_data_symbol%d [0:1023];\n' % (w, k) for k in range(4))
    assert decl in s, 'declarations of way ' + w
    s = s.replace(decl, '  (* no_rw_check , ram_style = "block" *) reg [31:0] ways_%s_data [0:1023];\n  reg [31:0] ways_%s_data_word;\n' % (w, w))
    rd = re.search(r'  always @\(\*\) begin\n    ways_%s_data_spinal_port0 = \{[^}]*\};\n  end\n  always @\(posedge clk\) begin\n    if\((\w+)\) begin\n(      _zz_ways_%s_datasymbol_read\w* <= ways_%s_data_symbol\d\[(\w+)\];\n){4}    end\n  end\n' % (w, w, w), s)
    assert rd, 'read of way ' + w
    en, addr = rd.group(1), rd.group(3)
    s = s.replace(rd.group(0), '  always @(*) begin\n    ways_%s_data_spinal_port0 = ways_%s_data_word;\n  end\n  always @(posedge clk) begin\n    if(%s) begin\n      ways_%s_data_word <= ways_%s_data[%s];\n    end\n  end\n' % (w, w, en, w, w, addr))
    wr = re.search(r'  always @\(posedge clk\) begin\n(    if\(dataWriteCmd_payload_mask\[\d\] && (\w+)\) begin\n      ways_%s_data_symbol\d\[(\w+)\] <= (\w+)\[\d+ : \d+\];\n    end\n){4}  end\n' % w, s)
    assert wr, 'write of way ' + w
    wen, waddr, wdata = wr.group(2), wr.group(3), wr.group(4)
    s = s.replace(wr.group(0), '  always @(posedge clk) begin\n    if(%s) begin\n' % wen + ''.join(
        '      if(dataWriteCmd_payload_mask[%d]) ways_%s_data[%s][%d:%d] <= %s[%d:%d];\n' % (k, w, waddr, 8 * k + 7, 8 * k, wdata, 8 * k + 7, 8 * k) for k in range(4)) + '    end\n  end\n')
s = re.sub(r'  reg \[7:0\] _zz_ways_\d_datasymbol_read(_\d)?;\n', '', s)
assert 'datasymbol' not in s, 'byte reads left'
assert 'data_symbol' not in s.replace('datasymbol', ''), 'byte memories left'
open(sys.argv[2], 'w').write(s)
print('tags/regfile to LUT RAM: %d + %d, data cache ways packed: %d' % (n1, n2, len(ways)))
