# The game CPU with its FPU (v0.24)

`VexRiscv_FullFpu.v` is LiteX's "full" VexRiscv (4 KB + 4 KB caches, RV32IM,
Wishbone) with VexRiscv's own FpuPlugin added: single precision, RV32IMF, its
register file in LUT RAM. Made from SpinalHDL/VexRiscv at commit baf7dc82 with
`GenCoreDefault.scala` from here (LiteX's generator, with `--fpu` added):

    (in a VexRiscv checkout, GenCoreDefault.scala copied to src/main/scala/vexriscv/,
     project/build.properties set to sbt.version=1.10.7 for Java 21)
    sbt "runMain vexriscv.GenCoreDefault --csrPluginConfig all --fpu true --outputFile VexRiscv_FullFpu"

`VexRiscv_Full.v` (no FPU, from pythondata-cpu-vexriscv) is kept beside it but no
longer built.
