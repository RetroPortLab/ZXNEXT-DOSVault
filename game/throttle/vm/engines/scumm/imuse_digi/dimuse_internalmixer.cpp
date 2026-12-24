/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "common/scummsys.h"
#include "common/mutex.h"
#include "common/serializer.h"
#include "common/textconsole.h"
#include "common/util.h"

#include "scumm/imuse_digi/dimuse_engine.h"
#include "scumm/imuse_digi/dimuse_internalmixer.h"

namespace Scumm {

IMuseDigiInternalMixer::IMuseDigiInternalMixer(Audio::Mixer *mixer, int sampleRate, bool isEarlyDiMUSE, bool lowLatencyMode) {
	_mixer = mixer;
	_sampleRate = sampleRate;
	_lowLatencyMode = lowLatencyMode;

	// Mark all separate streams for low latency mode as available...
	for (int i = 0; i < ARRAYSIZE(_separateStreams); i++) {
		_separateStreams[i] = nullptr;
	}

	_isEarlyDiMUSE = isEarlyDiMUSE;

	if (!_lowLatencyMode || _isEarlyDiMUSE)
		_stream = Audio::makeQueuingAudioStream(_sampleRate, _mixer->getOutputStereo());
	else
		_stream = nullptr;

	_radioChatter = 0;
	_amp8Table = nullptr;
}

IMuseDigiInternalMixer::~IMuseDigiInternalMixer() {
	free(_amp8Table);
	_amp8Table = nullptr;
}

// NEXTDOSVAULT: 12-bit and 16-bit samples were scaled with a table of 139 KB,
// more than the CPU's cache holds: a multiplication is as quick. The volume is
// 0 to 16, as in the table for the 8-bit ones; the sample 0 to 4095.
static inline int32 amp12Volume(int volume) {
	return volume ? (8 * volume - 1) * 16384 / 127 : 0;
}

static inline int16 amp12(int32 volume, int sample) {
	return ((sample - 2048) * volume) >> 14;
}

// Lookup table for a linear volume ramp (0 to 16) accounting for panning (-8 to 8)
static const int8 _stereoVolumeTable[284] = {
	0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,
	0,  0,  0,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,  2,  2,  2,  2,  0,  0,  1,  1,  1,  1,  2,  2,  2,
	2,  2,  3,  3,  3,  3,  3,  3,  0,  0,  1,  1,  2,  2,  2,  3,  3,  3,  3,  4,  4,  4,  4,  4,  4,  0,
	0,  1,  1,  2,  2,  3,  3,  4,  4,  4,  4,  5,  5,  5,  5,  5,  0,  1,  1,  2,  2,  3,  3,  4,  4,  5,
	5,  5,  6,  6,  6,  6,  6,  0,  1,  1,  2,  3,  3,  4,  4,  5,  5,  6,  6,  6,  7,  7,  7,  7,  0,  1,
	2,  2,  3,  4,  4,  5,  6,  6,  7,  7,  7,  8,  8,  8,  8,  0,  1,  2,  3,  3,  4,  5,  6,  6,  7,  7,
	8,  8,  9,  9,  9,  9,  0,  1,  2,  3,  4,  5,  6,  6,  7,  8,  8,  9,  9,  10, 10, 10, 10, 0,  1,  2,
	3,  4,  5,  6,  7,  8,  9,  9,  10, 10, 11, 11, 11, 11, 0,  1,  2,  3,  5,  6,  7,  8,  8,  9,  10, 11,
	11, 11, 12, 12, 12, 0,  1,  3,  4,  5,  6,  7,  8,  9,  10, 11, 11, 12, 12, 13, 13, 13, 0,  1,  3,  4,
	5,  7,  8,  9,  10, 11, 12, 12, 13, 13, 14, 14, 14, 0,  1,  3,  4,  6,  7,  8,  10, 11, 12, 12, 13, 14,
	14, 15, 15, 15, 0,  2,  3,  5,  6,  8,  9,  10, 11, 12, 13, 14, 15, 15, 16, 16, 16, 0,  0,  0
};

int IMuseDigiInternalMixer::init(int bytesPerSample, int numChannels, uint8 *mixBuf, int mixBufSize, int sizeSampleKB, int mixChannelsNum) {
	int amplitudeValue;
	int waveMixChannelsCount;
	int zeroCenterOffset;

	_outWordSize = bytesPerSample;
	_outChannelCount = numChannels;
	_mixBufSize = mixBufSize;
	_stereoReverseFlag = sizeSampleKB;
	_mixBuf = mixBuf;

	waveMixChannelsCount = mixChannelsNum;

	// We're allocating:
	// - The amplitude quantization table for 8-bit audio ((17 * 256) int16 == 2176 int32)
	// - The amplitude quantization table for 12-bit/16-bit audio ((17 * 4096) int16 == 34816 int32)
	//
	// For the first two tables 17 represents the volume range (0-16), while
	// 256 and 4096 are respectively the dynamic range for 8-bit and 12-bit audio;
	//
	// Every table is initialized with int16 values, but stored as int32 and manipulated
	// at different levels of granularity depending on the case (as uint32, uint16 or uint8).

	// NEXTDOSVAULT: no table for 12-bit and 16-bit audio: see amp12()
	const int total = 2176;
	int32 *tableMalloc = (int32 *)malloc(total * sizeof(int32));

	_amp8Table = tableMalloc;                  // Dim: 2176
	_softChannels = waveMixChannelsCount;

	if (tableMalloc) {
		// Any unpopulated cell is expected to be set to 0
		memset(tableMalloc, 0, total * sizeof(int32));
		zeroCenterOffset = 0;
		for (int i = 0; i < 17; i++) {
			amplitudeValue = -2048 * zeroCenterOffset;
			for (int j = 0; j < 256; j++) {
				((int16 *)&_amp8Table[i * 128])[j] = (int16)(amplitudeValue / 127);
				amplitudeValue += 16 * zeroCenterOffset;
			}

			zeroCenterOffset += 8;
			if (zeroCenterOffset == 8)
				zeroCenterOffset = 7;
		}

		// In low latency the following stream is still used
		// for FTSMUSH cutscenes, so let's still play it.
		if (!_lowLatencyMode || _isEarlyDiMUSE) {
			_mixer->playStream(
				Audio::Mixer::kPlainSoundType,
				&_channelHandle,
				_stream,
				-1,
				Audio::Mixer::kMaxChannelVolume);
		}

		return 0;
	} else {
		debug(5, "IMuseDigiInternalMixer::init(): ERROR: couldn't allocate mixer tables");
		return -1;
	}
}

void IMuseDigiInternalMixer::setRadioChatter() {
	_radioChatter = 1;
}
void IMuseDigiInternalMixer::clearRadioChatter() {
	_radioChatter = 0;
}

int IMuseDigiInternalMixer::clearMixerBuffer() {
	if (!_mixBuf)
		return -1;

	memset(_mixBuf, 0, _mixBufSize);

	return 0;
}

void IMuseDigiInternalMixer::mix(uint8 *srcBuf, int32 inFrameCount, int wordSize, int channelCount, int feedSize, int32 mixBufStartIndex, int volume, int pan, bool ftIs11025Hz) {
	int32 *ampTable = nullptr;
	int32 amp12 = 0;
	int rightChannelVolume;
	int leftChannelVolume;
	int channelVolume;
	int channelPan;

	if (_mixBuf && (wordSize == 8 || !_isEarlyDiMUSE)) {
		if (srcBuf) {
			if (inFrameCount) {
				if (channelCount == 1 && _outChannelCount == 2) {
					channelVolume = volume / 8;
					if (volume)
						++channelVolume;
					if (channelVolume >= 17)
						channelVolume = 16;
					channelPan = (pan / 8) - 8;
					if (pan > 64)
						++channelPan;

					channelPan = channelVolume == 0 ? 0 : channelPan;

					// Linear volume quantization from the lookup table
					rightChannelVolume = _stereoVolumeTable[17 * channelVolume + channelPan];
					leftChannelVolume = _stereoVolumeTable[17 * channelVolume - channelPan];
					if (wordSize == 8) {
						mixBits8ConvertToStereo(
							srcBuf,
							inFrameCount,
							feedSize,
							mixBufStartIndex,
							&_amp8Table[leftChannelVolume * 128],
							&_amp8Table[rightChannelVolume * 128],
							ftIs11025Hz);
					} else if (wordSize == 12) {
						mixBits12ConvertToStereo(
							srcBuf,
							inFrameCount,
							feedSize,
							mixBufStartIndex,
							amp12Volume(leftChannelVolume),
							amp12Volume(rightChannelVolume));
					} else {
						mixBits16ConvertToStereo(
							srcBuf,
							inFrameCount,
							feedSize,
							mixBufStartIndex,
							amp12Volume(leftChannelVolume),
							amp12Volume(rightChannelVolume));
					}
				} else {
					channelVolume = volume / 8;
					if (volume)
						channelVolume++;
					if (channelVolume >= 17)
						channelVolume = 16;

					if (wordSize == 8)
						ampTable = &_amp8Table[channelVolume * 128];
					else
						amp12 = amp12Volume(channelVolume);

					if (_outChannelCount == 1) {
						if (channelCount == 1) {
							if (wordSize == 8) {
								mixBits8Mono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, ampTable, ftIs11025Hz);
							} else if (wordSize == 12) {
								mixBits12Mono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
							} else {
								mixBits16Mono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
							}
						} else if (wordSize == 8) {
							mixBits8ConvertToMono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, ampTable);
						} else if (wordSize == 12) {
							mixBits12ConvertToMono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
						} else {
							mixBits16ConvertToMono(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
						}
					} else if (wordSize == 8) {
						mixBits8Stereo(srcBuf, inFrameCount, feedSize, mixBufStartIndex, ampTable);
					} else if (wordSize == 12) {
						mixBits12Stereo(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
					} else {
						mixBits16Stereo(srcBuf, inFrameCount, feedSize, mixBufStartIndex, amp12);
					}
				}
			}
		}
	}
}

int IMuseDigiInternalMixer::loop(uint8 **destBuffer, int len) {
	int16 *mixBuffer = (int16 *)_mixBuf;
	uint8 *destBuffer_tmp = *destBuffer;

	if (!_mixBuf || !destBuffer || !len)
		return -1;

	if (_outChannelCount == 2)
		len *= 2;

	// NEXTDOSVAULT: the curve that softens the loudest parts was a table of 64 KB.
	// (Only 16-bit output, and no swapped channels: see waveOutInit)
	const int channels = _softChannels;
	for (int i = 0; i < len; i++) {
		const int v = mixBuffer[i], a = v < 0 ? -1 - v : v;
		const int out = MIN<uint32>((65534u * a / (2047 + a * (channels - 1) / channels) + 1) >> 1, 32767);
		((int16 *)destBuffer_tmp)[i] = v < 0 ? -1 - out : out;
	}

	return 0;
}

void IMuseDigiInternalMixer::setCurrentMixerBuffer(uint8 *newBuf) {
	// Used to swap mixer buffers in low latency mode
	_mixBuf = newBuf;
}

void IMuseDigiInternalMixer::endStream(int idx) {
	// We mark the stream as finished and then remove
	// the reference: in this way, the stream will have time
	// to flush the remaining sound data and will be disposed
	// by the mixer, while we freed up a slot for a new stream.
	if (_lowLatencyMode && idx != -1) {
		_separateStreams[idx]->finish();
		_separateStreams[idx] = nullptr;
	}
}

Audio::QueuingAudioStream *IMuseDigiInternalMixer::getStream(int idx) {
	if (!_lowLatencyMode || idx == -1) {
		// Stream for the original mode
		return _stream;
	} else if (!_separateStreams[idx]) {
		// New stream for a new sound
		_separateStreams[idx] = Audio::makeQueuingAudioStream(_sampleRate, _mixer->getOutputStereo());

		_mixer->playStream(
			Audio::Mixer::kPlainSoundType,
			&_separateChannelHandles[idx],
			_separateStreams[idx],
			-1,
			Audio::Mixer::kMaxChannelVolume);

		return _separateStreams[idx];
	} else {
		// On-going stream
		return _separateStreams[idx];
	}
}

void IMuseDigiInternalMixer::mixBits8Mono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 *ampTable, bool ftIs11025Hz) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;
	uint8 *ptr;
	int residualLength;
	int value;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	srcBuf_ptr = srcBuf;
	if (_isEarlyDiMUSE) {
		if (ftIs11025Hz) {
			if (inFrameCount - 1) {
				for (int i = 0; i < inFrameCount - 1; i++) {
					mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
					mixBufCurCell[1] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[1])) >> 1;
					mixBufCurCell += 2;
					srcBuf_ptr += 1;
				}
			}

			mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
			mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		} else {
			if (inFrameCount) {
				for (int i = 0; i < inFrameCount; i++) {
					mixBufCurCell[i] += *((int16 *)ampTable + srcBuf_ptr[i]);
				}
			}
		}
	} else {
		if (inFrameCount == feedSize) {
			if (_radioChatter) {
				ptr = srcBuf + 4;
				value = srcBuf[0] - 128 + srcBuf[1] - 128 + srcBuf[2] - 128 + srcBuf[3] - 128;
				if (feedSize) {
					for (int i = 0; i < feedSize; i++) {
						mixBufCurCell[i] += 4 * *((uint16 *)ampTable + (srcBuf_ptr[i] - (value >> 2)));
						value += ptr[i] - srcBuf_ptr[i];
					}
				}
			} else {
				if (feedSize) {
					for (int i = 0; i < feedSize; i++) {
						mixBufCurCell[i] += *((uint16 *)ampTable + srcBuf_ptr[i]);
					}
				}
			}
		} else if (2 * inFrameCount == feedSize) {
			if (inFrameCount - 1 != 0) {
				for (int i = 0; i < inFrameCount - 1; i++) {
					mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
					mixBufCurCell[1] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[1])) >> 1;
					mixBufCurCell += 2;
					srcBuf_ptr += 1;
				}
			}
			mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
			mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		} else if (2 * feedSize == inFrameCount) {
			if (feedSize) {
				for (int i = 0, j = 0; i < feedSize; i++, j += 2) {
					mixBufCurCell[i] += *((uint16 *)ampTable + srcBuf_ptr[j]);
				}
			}
		} else {
			residualLength = -inFrameCount;
			if (feedSize) {
				for (int i = 0; i < feedSize; i++) {
					mixBufCurCell[i] += *((uint16 *)ampTable + srcBuf_ptr[0]);
					// Seek the next srcBuf element until there's excess length
					for (residualLength += inFrameCount; residualLength >= 0; ++srcBuf_ptr)
						residualLength -= feedSize;
				}
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits12Mono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;
	int xorFlag;
	int residualLength;
	int term_1;
	int term_2;

	if ((inFrameCount & 1) != 0) {
		inFrameCount &= 0xFFFFFFFE;
		debug(5, "DiMUSE_InternalMixer::mixBits12Mono(): WARNING: odd inFrameCount with 12-bit data");
	}

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (inFrameCount / 2) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < inFrameCount / 2; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				srcBuf_ptr += 3;
				mixBufCurCell += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if ((inFrameCount / 2) - 1) {
			for (int i = 0; i < (inFrameCount / 2) - 1; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));

				mixBufCurCell[1] += (amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									 amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))) >> 1;

				mixBufCurCell[2] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				mixBufCurCell[3] += (amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									 amp12(ampTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 4;
			}
		}

		mixBufCurCell[0] +=  amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[1] +=  (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
			                + amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
		mixBufCurCell[2] +=  amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[3] +=  amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				srcBuf_ptr += 3;
			}
		}
	} else {
		xorFlag = 0;
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				if (xorFlag) {
					term_1 = (srcBuf_ptr[1] & 0xF0) << 4;
					term_2 = srcBuf_ptr[2];
				} else {
					term_1 = (srcBuf_ptr[1] & 0xF) << 8;
					term_2 = srcBuf_ptr[0];
				}

				mixBufCurCell[i] += amp12(ampTable, (term_2 | term_1));
				residualLength += inFrameCount;
				while (residualLength >= 0) {
					residualLength -= feedSize;
					xorFlag ^= 1u;
					if (!xorFlag)
						srcBuf_ptr += 3;
				}
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits16Mono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint16 *mixBufCurCell;
	uint16 *srcBuf_ptr;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += amp12(ampTable, ((int16)srcBuf_ptr[i] >> 4) + 2048);
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = (uint16 *)srcBuf;
		int i = 0;
		if (inFrameCount - 1 != 0) {
			for (i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += amp12(ampTable, ((int16)srcBuf_ptr[i] >> 4) + 2048);
				mixBufCurCell[1] += (amp12(ampTable, ((int16)srcBuf_ptr[i] >> 4) + 2048)
							       + amp12(ampTable, ((int16)srcBuf_ptr[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell += 2;
			}
		}
		mixBufCurCell[0] += amp12(ampTable, ((int16)srcBuf_ptr[i] >> 4) + 2048);
		mixBufCurCell[1] += amp12(ampTable, ((int16)srcBuf_ptr[i] >> 4) + 2048);
	} else {
		if (2 * feedSize == inFrameCount) {
			if (feedSize) {
				srcBuf_ptr = (uint16 *)srcBuf;
				for (int i = 0; i < feedSize; i++) {
					mixBufCurCell[i] += amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048);
					srcBuf_ptr += 2;
				}
			}
		} else {
			residualLength = -inFrameCount;

			if (feedSize) {
				srcBuf_ptr = (uint16 *)srcBuf;
				for (int i = 0; i < feedSize; i++) {
					mixBufCurCell[i] += amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048);

					for (residualLength += inFrameCount; residualLength >= 0; ++srcBuf_ptr)
						residualLength -= feedSize;
				}
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits8ConvertToMono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 *ampTable) {
	uint8 *srcBuf_ptr;
	int residualLength;
	uint16 *mixBufCurCell;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	srcBuf_ptr = srcBuf;
	if (inFrameCount == feedSize) {
		if (feedSize) {
			for (int i = 0, j = 0; i < feedSize; i++, j += 2) {
				mixBufCurCell[i] += (2 * *((int16 *)ampTable + srcBuf_ptr[j])) >> 1;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		if (inFrameCount != 1) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[0])) >> 1;
				int term_1 = (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[3])) >> 1;
				int term_2 =  *((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[2]);
				mixBufCurCell[1] += ((term_2 >> 1) + term_1) >> 1;

				srcBuf_ptr += 2;
				mixBufCurCell += 2;
			}
		}
		mixBufCurCell[0] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[0])) >> 1;
		mixBufCurCell[1] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[0])) >> 1;
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			for (int i = 0, j = 0; i < feedSize; i++, j += 4) {
				mixBufCurCell[i] += (2 * *((int16 *)ampTable + srcBuf_ptr[j])) >> 1;
			}
		}
	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[1])) >> 1;
				// Skip srcBuf elements until there's excess length
				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 2)
					residualLength -= feedSize;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits12ConvertToMono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint8 *srcBuf_ptr;
	int residualLength;
	uint16 *mixBufCurCell;
	int term_1;
	int term_2;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;

			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8))) +
									 amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
				srcBuf_ptr += 3;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				term_1 = amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF0) << 8)));
				term_2 = amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF)  << 4)));

				mixBufCurCell[0] += (term_1 + term_2) >> 1;
				mixBufCurCell[1] += (((term_1 + amp12(ampTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1)
								   + ((term_2 + amp12(ampTable, (srcBuf_ptr[5] | ((srcBuf_ptr[4] & 0xF0) << 4)))) >> 1)) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 2;
			}
		}

		mixBufCurCell[0] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
						   + amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
		mixBufCurCell[1] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
						   + amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;


	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;

			for (int i = 0; i < feedSize; i++) {

				mixBufCurCell[i] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
								   + amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;

				srcBuf_ptr += 6;
			}
		}
	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
								   + amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;

				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 3)
					residualLength -= feedSize;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits16ConvertToMono(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint16 *mixBufCurCell;
	uint16 *srcBuf_ptr;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)
								   + amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)) >> 1;
				srcBuf_ptr += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = (uint16 *)srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += (amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)
								   + amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)) >> 1;

				mixBufCurCell[1] +=  (((amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)
									+   amp12(ampTable, ((int16)srcBuf_ptr[2] >> 4) + 2048)) >> 1)
									+ ((amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)
									+   amp12(ampTable, ((int16)srcBuf_ptr[3] >> 4) + 2048)) >> 1)) >> 1;
				mixBufCurCell += 2;
				srcBuf_ptr += 2;
			}
		}

		mixBufCurCell[0] += (amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)
						   + amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)) >> 1;
		mixBufCurCell[1] += (amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)
						   + amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)) >> 1;
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)
								   + amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)) >> 1;
				srcBuf_ptr += 4;
			}
		}
	} else {
		residualLength = -inFrameCount;

		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[i] += (amp12(ampTable, ((int16)srcBuf_ptr[0] >> 4) + 2048)
								   + amp12(ampTable, ((int16)srcBuf_ptr[1] >> 4) + 2048)) >> 1;

				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 2)
					residualLength -= feedSize;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits8ConvertToStereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 *leftAmpTable, int32 *rightAmpTable, bool ftIs11025Hz) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;
	uint8 *ptr;
	int value;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[4 * mixBufStartIndex]);
	if (_isEarlyDiMUSE) {
		if (ftIs11025Hz) {
			srcBuf_ptr = srcBuf;
			int i = 0;
			if (inFrameCount - 1 != 0) {
				for (i = 0; i < inFrameCount - 1; i++) {
					mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
					mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
					mixBufCurCell[2] += (*((int16 *)leftAmpTable  + srcBuf_ptr[i]) + *((int16 *)leftAmpTable  + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell[3] += (*((int16 *)rightAmpTable + srcBuf_ptr[i]) + *((int16 *)rightAmpTable + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell += 4;
				}
			}
			mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
			mixBufCurCell[2] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[3] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
		} else {
			srcBuf_ptr = srcBuf;
			if (inFrameCount) {
				for (int i = 0; i < inFrameCount; i++) {
					mixBufCurCell[0] += *((int16 *)leftAmpTable  + srcBuf_ptr[i]);
					mixBufCurCell[1] += *((int16 *)rightAmpTable + srcBuf_ptr[i]);
					mixBufCurCell += 2;
				}
			}
		}
	} else {
		if (feedSize == inFrameCount) {
			if (_radioChatter) {
				srcBuf_ptr = srcBuf;
				ptr = srcBuf + 4;
				value = srcBuf[0] - 128 + srcBuf[1] - 128 + srcBuf[2] - 128 + srcBuf[3] - 128;
				if (feedSize) {
					for (int i = 0; i < feedSize; i++) {
						mixBufCurCell[0] += 4 * *((uint16 *)leftAmpTable  + (srcBuf_ptr[i] - (value >> 2)));
						mixBufCurCell[1] += 4 * *((uint16 *)rightAmpTable + (srcBuf_ptr[i] - (value >> 2)));
						value += ptr[i] - srcBuf_ptr[i];
						mixBufCurCell += 2;
					}
				}
			} else {
				if (feedSize) {
					srcBuf_ptr = srcBuf;
					for (int i = 0; i < feedSize; i++) {
						mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
						mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
						mixBufCurCell += 2;
					}
				}
			}
		} else if (2 * inFrameCount == feedSize) {
			srcBuf_ptr = srcBuf;
			int i = 0;
			if (inFrameCount - 1 != 0) {
				for (i = 0; i < inFrameCount - 1; i++) {
					mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
					mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
					mixBufCurCell[2] += (*((int16 *)leftAmpTable  + srcBuf_ptr[i]) + *((int16 *)leftAmpTable  + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell[3] += (*((int16 *)rightAmpTable + srcBuf_ptr[i]) + *((int16 *)rightAmpTable + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell += 4;
				}
			}
			mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
			mixBufCurCell[2] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[3] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
		} else if (2 * feedSize == inFrameCount) {
			if (feedSize) {
				srcBuf_ptr = srcBuf;
				for (int i = 0; i < feedSize; i++) {
					mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[0]);
					mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[0]);
					mixBufCurCell += 2;
					srcBuf_ptr += 2;
				}
			}
		} else if (4 * inFrameCount == feedSize) {
			srcBuf_ptr = srcBuf;
			int i = 0;
			if (inFrameCount - 1 != 0) {
				for (i = 0; i < inFrameCount - 1; i++) {
					mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
					mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
					mixBufCurCell[2] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
					mixBufCurCell[3] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);

					mixBufCurCell[4] += (*((int16 *)leftAmpTable  + srcBuf_ptr[i]) + *((int16 *)leftAmpTable  + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell[5] += (*((int16 *)rightAmpTable + srcBuf_ptr[i]) + *((int16 *)rightAmpTable + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell[6] += (*((int16 *)leftAmpTable  + srcBuf_ptr[i]) + *((int16 *)leftAmpTable  + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell[7] += (*((int16 *)rightAmpTable + srcBuf_ptr[i]) + *((int16 *)rightAmpTable + srcBuf_ptr[i + 1])) >> 1;
					mixBufCurCell += 8;
				}
			}
			mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
			mixBufCurCell[2] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[3] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);

			mixBufCurCell[4] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[5] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
			mixBufCurCell[6] += *((uint16 *)leftAmpTable  + srcBuf_ptr[i]);
			mixBufCurCell[7] += *((uint16 *)rightAmpTable + srcBuf_ptr[i]);
		} else {
			residualLength = -inFrameCount;
			if (feedSize) {
				srcBuf_ptr = srcBuf;
				for (int i = 0; i < feedSize; i++) {
					mixBufCurCell[0] += *((uint16 *)leftAmpTable  + srcBuf_ptr[0]);
					mixBufCurCell[1] += *((uint16 *)rightAmpTable + srcBuf_ptr[0]);
					mixBufCurCell += 2;

					for (residualLength += inFrameCount; residualLength > 0; ++srcBuf_ptr)
						residualLength -= feedSize;
				}
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits12ConvertToStereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 leftAmpTable, int32 rightAmpTable) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;

	int xorFlag;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[4 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (inFrameCount / 2) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < (inFrameCount / 2); i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[2] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[3] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				srcBuf_ptr += 3;
				mixBufCurCell += 4;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if ((inFrameCount / 2) - 1 != 0) {
			for (int i = 0; i < (inFrameCount / 2) - 1; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));

				mixBufCurCell[2] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))
								   + amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))) >> 1;

				mixBufCurCell[3] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))
								   + amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))) >> 1;

				mixBufCurCell[4] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[5] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				mixBufCurCell[6] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									 amp12(leftAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;

				mixBufCurCell[7] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									 amp12(rightAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 8;
			}
		}
		mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
		mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));

		mixBufCurCell[2] += (amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
						   + amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;

		mixBufCurCell[3] += (amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
						   + amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;

		mixBufCurCell[4] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[5] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[6] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[7] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				srcBuf_ptr += 3;
				mixBufCurCell += 2;
			}
		}
	} else if (4 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if ((inFrameCount / 2) - 1 != 0) {
			for (int i = 0; i < (inFrameCount / 2) - 1; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				mixBufCurCell[2] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
				mixBufCurCell[3] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));

				mixBufCurCell[4] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)))) >> 1;
				mixBufCurCell[5] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)))) >> 1;
				mixBufCurCell[6] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)))) >> 1;
				mixBufCurCell[7] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)))) >> 1;

				mixBufCurCell[8]  += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[9]  += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[10] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[11] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				mixBufCurCell[12] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									  amp12(leftAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[13] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									  amp12(rightAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[14] += (amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									  amp12(leftAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[15] += (amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) +
									  amp12(rightAmpTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 16;
			}
		}
		mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
		mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
		mixBufCurCell[2] += amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));
		mixBufCurCell[3] += amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8)));

		mixBufCurCell[4] += (amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8))) + amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
		mixBufCurCell[5] += (amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8))) + amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
		mixBufCurCell[6] += (amp12(leftAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8))) + amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;
		mixBufCurCell[7] += (amp12(rightAmpTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF) << 8))) + amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))) >> 1;

		mixBufCurCell[8] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[9] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[10] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[11] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

		mixBufCurCell[12] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[13] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[14] += amp12(leftAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[15] += amp12(rightAmpTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
	} else {
		xorFlag = 0;
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				if (xorFlag) {
					mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[2] | (srcBuf_ptr[1] & 0xF0) << 4));
					mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[2] | (srcBuf_ptr[1] & 0xF0) << 4));
				} else {
					mixBufCurCell[0] += amp12(leftAmpTable, (srcBuf_ptr[0] | (srcBuf_ptr[1] & 0xF)  << 8));
					mixBufCurCell[1] += amp12(rightAmpTable, (srcBuf_ptr[0] | (srcBuf_ptr[1] & 0xF)  << 8));
				}

				residualLength += inFrameCount;
				while (residualLength > 0) {
					residualLength -= feedSize;
					xorFlag ^= 1u;
					if (!xorFlag)
						srcBuf_ptr += 3;
				}

				mixBufCurCell += 2;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits16ConvertToStereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 leftAmpTable, int32 rightAmpTable) {
	uint16 *mixBufCurCell;
	uint16 *srcBuf_tmp;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[2 * mixBufStartIndex]);

	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_tmp = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_tmp = (uint16 *)srcBuf;
		int i = 0;
		if (inFrameCount - 1 != 0) {
			for (i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);

				mixBufCurCell[2] += (amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048)
								   + amp12(leftAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;

				mixBufCurCell[3] += (amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048)
								   + amp12(rightAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell += 4;
			}
		}
		mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[2] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[3] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_tmp = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[0] >> 4) + 2048);
				mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[0] >> 4) + 2048);
				srcBuf_tmp += 2;
				mixBufCurCell += 2;
			}
		}
	} else if (4 * inFrameCount == feedSize) {
		srcBuf_tmp = (uint16 *)srcBuf;
		int i = 0;
		if (inFrameCount - 1 != 0) {
			for (i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell[2] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
				mixBufCurCell[3] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);

				mixBufCurCell[4] += (amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048) + amp12(leftAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell[5] += (amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048) + amp12(rightAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell[6] += (amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048) + amp12(leftAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell[7] += (amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048) + amp12(rightAmpTable, ((int16)srcBuf_tmp[i + 1] >> 4) + 2048)) >> 1;
				mixBufCurCell += 8;
			}
		}
		mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[2] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[3] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);

		mixBufCurCell[4] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[5] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[6] += amp12(leftAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
		mixBufCurCell[7] += amp12(rightAmpTable, ((int16)srcBuf_tmp[i] >> 4) + 2048);
	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_tmp = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(leftAmpTable, ((int16)srcBuf_tmp[0] >> 4) + 2048);
				mixBufCurCell[1] += amp12(rightAmpTable, ((int16)srcBuf_tmp[0] >> 4) + 2048);

				for (residualLength += inFrameCount; residualLength > 0; ++srcBuf_tmp)
					residualLength -= feedSize;

				mixBufCurCell += 2;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits8Stereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 *ampTable) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[4 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
				srcBuf_ptr += 2;
				mixBufCurCell += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
				mixBufCurCell[2] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[2])) >> 1;
				mixBufCurCell[3] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[3])) >> 1;
				mixBufCurCell += 4;
				srcBuf_ptr += 2;
			}
		}
		mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
		mixBufCurCell[2] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[3] += *((uint16 *)ampTable + srcBuf_ptr[1]);
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
				srcBuf_ptr += 4;
				mixBufCurCell += 2;
			}
		}
	} else if (4 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
				mixBufCurCell[2] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[3] += *((uint16 *)ampTable + srcBuf_ptr[1]);

				mixBufCurCell[4] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[2])) >> 1;
				mixBufCurCell[5] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[3])) >> 1;
				mixBufCurCell[6] += (*((int16 *)ampTable + srcBuf_ptr[0]) + *((int16 *)ampTable + srcBuf_ptr[2])) >> 1;
				mixBufCurCell[7] += (*((int16 *)ampTable + srcBuf_ptr[1]) + *((int16 *)ampTable + srcBuf_ptr[3])) >> 1;

				mixBufCurCell += 8;
				srcBuf_ptr += 2;
			}
		}
		mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
		mixBufCurCell[2] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[3] += *((uint16 *)ampTable + srcBuf_ptr[1]);

		mixBufCurCell[4] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[5] += *((uint16 *)ampTable + srcBuf_ptr[1]);
		mixBufCurCell[6] += *((uint16 *)ampTable + srcBuf_ptr[0]);
		mixBufCurCell[7] += *((uint16 *)ampTable + srcBuf_ptr[1]);
	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *((uint16 *)ampTable + srcBuf_ptr[0]);
				mixBufCurCell[1] += *((uint16 *)ampTable + srcBuf_ptr[1]);
				mixBufCurCell += 2;
				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 2)
					residualLength -= feedSize;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits12Stereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint16 *mixBufCurCell;
	uint8 *srcBuf_ptr;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[4 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;

			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				srcBuf_ptr += 3;
				mixBufCurCell += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[2] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)))
								   + amp12(ampTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[3] += (amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)))
								   + amp12(ampTable, (srcBuf_ptr[5] | ((srcBuf_ptr[4] & 0xF0) << 4)))) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 4;
			}
		}
		mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[2] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[3] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = srcBuf;

			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				srcBuf_ptr += 6;
				mixBufCurCell += 2;
			}
		}
	} else if (4 * inFrameCount == feedSize) {
		srcBuf_ptr = srcBuf;
		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
				mixBufCurCell[2] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[3] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				mixBufCurCell[4] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8))) + amp12(ampTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[5] += (amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(ampTable, (srcBuf_ptr[5] | ((srcBuf_ptr[4] & 0xF0) << 4)))) >> 1;
				mixBufCurCell[6] += (amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8))) + amp12(ampTable, (srcBuf_ptr[3] | ((srcBuf_ptr[4] & 0xF)  << 8)))) >> 1;
				mixBufCurCell[7] += (amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4))) + amp12(ampTable, (srcBuf_ptr[5] | ((srcBuf_ptr[4] & 0xF0) << 4)))) >> 1;

				srcBuf_ptr += 3;
				mixBufCurCell += 8;
			}
		}
		mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[2] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[3] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

		mixBufCurCell[4] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[5] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
		mixBufCurCell[6] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
		mixBufCurCell[7] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));
	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = srcBuf;

			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += amp12(ampTable, (srcBuf_ptr[0] | ((srcBuf_ptr[1] & 0xF)  << 8)));
				mixBufCurCell[1] += amp12(ampTable, (srcBuf_ptr[2] | ((srcBuf_ptr[1] & 0xF0) << 4)));

				mixBufCurCell += 2;
				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 3)
					residualLength -= feedSize;
			}
		}
	}
}

void IMuseDigiInternalMixer::mixBits16Stereo(uint8 *srcBuf, int32 inFrameCount, int feedSize, int32 mixBufStartIndex, int32 ampTable) {
	uint16 *mixBufCurCell;
	uint16 *srcBuf_ptr;
	int residualLength;

	mixBufCurCell = (uint16 *)(&_mixBuf[4 * mixBufStartIndex]);
	if (feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;

			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
				srcBuf_ptr += 2;
				mixBufCurCell += 2;
			}
		}
	} else if (2 * inFrameCount == feedSize) {
		srcBuf_ptr = (uint16 *)srcBuf;

		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[2] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[3] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

				mixBufCurCell += 4;
				srcBuf_ptr += 2;
			}
		}
		mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[2] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[3] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

	} else if (2 * feedSize == inFrameCount) {
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + ((((int16)srcBuf_ptr[0] & (int16)0xFFF7)) >> 3) + 4096);
				mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + ((((int16)srcBuf_ptr[1] & (int16)0xFFF7)) >> 3) + 4096);
				mixBufCurCell += 2;
				srcBuf_ptr += 4;
			}
		}
	} else if (4 * inFrameCount == feedSize) {
		srcBuf_ptr = (uint16 *)srcBuf;

		if (inFrameCount - 1 != 0) {
			for (int i = 0; i < inFrameCount - 1; i++) {
				mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[2] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[3] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

				mixBufCurCell[4] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[5] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[6] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[7] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

				mixBufCurCell += 8;
				srcBuf_ptr += 2;
			}
		}
		mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[2] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[3] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

		mixBufCurCell[4] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[5] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[6] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
		mixBufCurCell[7] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

	} else {
		residualLength = -inFrameCount;
		if (feedSize) {
			srcBuf_ptr = (uint16 *)srcBuf;
			for (int i = 0; i < feedSize; i++) {
				mixBufCurCell[0] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[0] & (int16)0xFFF7) >> 3) + 4096);
				mixBufCurCell[1] += *(uint16 *)((int8 *)ampTable + (((int16)srcBuf_ptr[1] & (int16)0xFFF7) >> 3) + 4096);

				for (residualLength += inFrameCount; residualLength >= 0; srcBuf_ptr += 2)
					residualLength -= feedSize;
			}
		}
	}
}

} // End of namespace Scumm
