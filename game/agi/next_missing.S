# NEXTDOSVAULT: the functions of ScummVM that only versions of the games for
# other machines, or later games, would call: they end the program with a message
# (next_main.cpp).  Made by tools/scumm_missing.py
# GPL-3.0 or later
	.text
	.align 2
next_missing:
	mv a0, ra
	tail next_missing_called
	.global _ZN5Audio10MidiPlayer10syncVolumeEv
	.set _ZN5Audio10MidiPlayer10syncVolumeEv, next_missing
	.global _ZN5Audio10MidiPlayer12createDriverEi
	.set _ZN5Audio10MidiPlayer12createDriverEi, next_missing
	.global _ZN5Audio10MidiPlayer13timerCallbackEPv
	.set _ZN5Audio10MidiPlayer13timerCallbackEPv, next_missing
	.global _ZN5Audio10MidiPlayer4sendEm
	.set _ZN5Audio10MidiPlayer4sendEm, next_missing
	.global _ZN5Audio10MidiPlayer4stopEv
	.set _ZN5Audio10MidiPlayer4stopEv, next_missing
	.global _ZN5Audio10MidiPlayer5pauseEv
	.set _ZN5Audio10MidiPlayer5pauseEv, next_missing
	.global _ZN5Audio10MidiPlayer6resumeEv
	.set _ZN5Audio10MidiPlayer6resumeEv, next_missing
	.global _ZN5Audio10MidiPlayer7onTimerEv
	.set _ZN5Audio10MidiPlayer7onTimerEv, next_missing
	.global _ZN5Audio10MidiPlayer9metaEventEhPKht
	.set _ZN5Audio10MidiPlayer9metaEventEhPKht, next_missing
	.global _ZN5Audio10MidiPlayer9setVolumeEi
	.set _ZN5Audio10MidiPlayer9setVolumeEi, next_missing
	.global _ZN5Audio10MidiPlayerC2Ev
	.set _ZN5Audio10MidiPlayerC2Ev, next_missing
	.global _ZN5Audio10MidiPlayerD2Ev
	.set _ZN5Audio10MidiPlayerD2Ev, next_missing
	.global _ZN6Common24convertBiDiStringByLinesERKNS_6StringENS_8CodePageENS_13BiDiParagraphE
	.set _ZN6Common24convertBiDiStringByLinesERKNS_6StringENS_8CodePageENS_13BiDiParagraphE, next_missing
	.global _ZN6Common9DiskImage13releaseStreamEv
	.set _ZN6Common9DiskImage13releaseStreamEv, next_missing
	.global _ZN6Common9DiskImage4openERKNS_6FSNodeE
	.set _ZN6Common9DiskImage4openERKNS_6FSNodeE, next_missing
	.global _ZN6Common9DiskImage4readEPvmm
	.set _ZN6Common9DiskImage4readEPvmm, next_missing
	.global _ZN8Graphics9AmigaFontC1EPN6Common18SeekableReadStreamE
	.set _ZN8Graphics9AmigaFontC1EPN6Common18SeekableReadStreamE, next_missing
	.global _ZN8Graphics9AmigaFontD1Ev
	.set _ZN8Graphics9AmigaFontD1Ev, next_missing
	.global _ZNK8Graphics9AmigaFont8drawCharEPNS_7SurfaceEmiim
	.set _ZNK8Graphics9AmigaFont8drawCharEPNS_7SurfaceEmiim, next_missing
	.global gScummVMVersion
	.set gScummVMVersion, next_missing
