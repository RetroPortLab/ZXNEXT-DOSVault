# NEXTDOSVAULT Vivado build (non-project mode)
#
#   Vivado Tcl Shell:   cd C:/RetroPortLab/NextCores/NEXTDOSVAULT/nextdosvault/vivado
#                       source build.tcl
#   Command Prompt:     vivado -mode batch -source build.tcl
#
# Output: build/nextdosvault.bit.  Needs Vivado 2020.2 or newer (the free
# edition covers the XC7A35T).  The menu firmware comes ready-built
# (fw/hex/fw_?.hex, made by fw/build.py).

set start_dir [pwd]
catch {close_design -quiet}
catch {close_project -quiet}
set part xc7a35tcsg324-2
set root [file normalize [file dirname [info script]]/..]
set out  [file normalize [file dirname [info script]]/build]
set name nextdosvault
puts "NEXTDOSVAULT build"
file mkdir $out

# ---- (0.67) the version: one line in ../VERSION, and from there into the
# .bit header (the UserID, which TBBLUE.FW 1.48 reads to offer updates), the
# core.cfg name and the release; the firmware must carry the same one.  The
# Tcl is the Next cores' shared one (NextCores/tools_misc/corever), or this
# repository's copy, tools/make_version.tcl.
set mvtcl [file normalize $root/../../tools_misc/corever/make_version.tcl]
if {![file exists $mvtcl]} { set mvtcl $root/tools/make_version.tcl }
source $mvtcl
set fwver [nextcore_version $root]

# ---- the Next's cores screen shows the name in core.cfg: keep the version
# on the end of it
set cfgfile $root/sdcard/machines/nextdosvault/core.cfg
set fh [open $cfgfile r]; fconfigure $fh -translation binary; set cfgtxt [read $fh]; close $fh
if {[regexp -line {^name=([^\r\n]*)} $cfgtxt -> corename]} {
	regsub {\s+[0-9]+(\.[0-9]+)+\s*$} $corename "" corename
	regsub -line {^name=[^\r\n]*} $cfgtxt "name=$corename $fwver" newtxt
	if {$newtxt ne $cfgtxt} {
		set fh [open $cfgfile w]; fconfigure $fh -translation binary; puts -nonewline $fh $newtxt; close $fh
	}
	puts "core.cfg: name=$corename $fwver"
}

# ---- sources: the game CPU and the music chip
set rtl $root/rtl
read_verilog $rtl/vexriscv/VexRiscv_FullFpu.v
read_verilog [glob $rtl/jtopl/*.v]

# ---- the Next side
read_verilog [list \
	$root/next/dosvaultnext_top.v \
	$root/next/doomnext_core.v \
	$root/next/game_sys.v \
	$root/next/esp_uart.v \
	$root/next/pi_link.v \
	$root/next/pi_pager.v \
	$root/next/span_engine.v \
	$root/next/sram_arb.v \
	$root/next/sound_doom.v \
	$root/next/resample.v \
	$root/next/fx.v \
	$root/next/wavetable.v \
	$root/next/video_doom.v \
	$root/next/clocks_doom.v \
	$root/next/next_io.v \
	$root/next/host_soc.v \
	$root/next/picorv32.v \
	$root/next/osd.v ]
read_verilog -sv [glob $root/next/hdmi/*.sv]

# the firmware: 15 block RAMs of 1K words, fw_a.hex ... (fw/build.py)
set fwdir $root/fw/hex
puts "firmware: $fwdir/fw_*.hex"
nextcore_check_fw [glob $fwdir/fw_?.hex] "NEXTDOSVAULT $fwver"
set mems [list]
foreach f [glob $fwdir/fw_?.hex] { file copy -force $f $out/; lappend mems $out/[file tail $f] }
# (and the sound's two filters)
foreach f {resample.hex wavetable.hex fx.hex} { file copy -force $root/next/$f $out/; lappend mems $out/$f }
read_mem $mems

read_xdc $root/vivado/nextdosvault_ks3.xdc

cd $out

# ---- synthesis
synth_design -top dosvaultnext_top -part $part -flatten_hierarchy rebuilt -directive Default -include_dirs [list $rtl]
write_checkpoint -force $out/post_synth.dcp
report_utilization -file $out/utilization_synth.rpt
# (per module too, so a design that won't place can still be read)
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_synth_hier.rpt

# ---- implementation
opt_design
place_design
phys_opt_design
route_design
write_checkpoint -force $out/post_route.dcp
report_utilization    -file $out/utilization.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_hier.rpt
report_timing_summary -file $out/timing.rpt -max_paths 20
report_drc            -file $out/drc.rpt

set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
puts "NEXTDOSVAULT: worst setup slack $wns ns"
if {$wns < 0} { puts "WARNING: timing not met, see build/timing.rpt" }

# ---- bitstream (0.67: the version in the header's UserID; build/version.txt
# for build_all's check)
set_property BITSTREAM.GENERAL.COMPRESS TRUE [current_design]
nextcore_set_userid $fwver $out
write_bitstream -force $out/$name.bit
puts "NEXTDOSVAULT: wrote $out/$name.bit"
close_design -quiet

cd $start_dir
