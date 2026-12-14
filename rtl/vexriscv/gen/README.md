# The game CPU with its FPU (v0.24) and bigger caches (v0.25)

`VexRiscv_FullFpu.v` is LiteX's "full" VexRiscv (RV32IM, Wishbone) with
VexRiscv's own FpuPlugin added: single precision, RV32IMF, its register file in
LUT RAM. From v0.25 its caches are 8 KB two-way for code and 8 KB two-way for
data (v0.24: 4 KB + 4 KB, one way): Quake runs about 40% faster with them.

Made from SpinalHDL/VexRiscv at commit baf7dc82 with `GenCoreDefault.scala` from
here (LiteX's generator, with `--fpu`, `--iCacheWays` and `--dCacheWays` added),
then `pack_rams.py`:

    (in a VexRiscv checkout, GenCoreDefault.scala copied to src/main/scala/vexriscv/,
     project/build.properties set to sbt.version=1.10.7 for Java 21)
    sbt "runMain vexriscv.GenCoreDefault --csrPluginConfig all --fpu true --iCacheSize 8192 --iCacheWays 2 --dCacheSize 8192 --dCacheWays 2 --outputFile VexRiscv_FullFpu8k"
    python3 pack_rams.py VexRiscv_FullFpu8k.v VexRiscv_FullFpu.v

`pack_rams.py` saves block RAM: each data cache way becomes one 32-bit memory
with byte writes (one RAMB36, where SpinalHDL's four byte memories took four
half-empty RAMB18), and the cache tags and the CPU's register file go in LUT RAM.
The CPU then takes 4 block RAM tiles (v0.24: 5).

`VexRiscv_Full.v` (no FPU, from pythondata-cpu-vexriscv) is kept beside it but no
longer built.
