#pragma once
// Where things are in a ProTracker module (4 channels, 31 samples, 64-row patterns).
#include "core/Types.h"

namespace encore {

/// Where things are in a module of 31 samples. One of 15, the oldest
/// kind, has no mark, and its song comes 16 samples' records sooner.
namespace modRec {
constexpr std::size_t title = 0;
constexpr std::size_t samples = 20;        ///< the samples' records, one after another
constexpr std::size_t song = 950;          ///< songRec, after the 31st sample's record
constexpr std::size_t mark = 1080;         ///< four letters: "M.K." and the like
constexpr std::size_t patterns = 1084;
}  // namespace modRec

/// A note in a pattern: the sample's number is split between the high
/// halves of its first and third bytes; the period is twelve bits, the effect four.
namespace noteRec {
constexpr std::size_t period = 0;  ///< its top four bits in the low half, with the sample's high half above
constexpr std::size_t periodLow = 1;
constexpr std::size_t effect = 2;  ///< in the low half, the sample's low half above
constexpr std::size_t param = 3;
}  // namespace noteRec

/// A sample's record. Its words are big-endian, and count words.
namespace sampleRec {
constexpr std::size_t size = 30;
constexpr std::size_t length = 22;
constexpr std::size_t finetune = 24, volume = 25;
constexpr std::size_t loopStart = 26, loopLength = 28;
}  // namespace sampleRec

/// The song: how many places it has, where it starts
/// again, and the pattern at each of 128 places.
namespace songRec {
constexpr std::size_t length = 0, restart = 1, order = 2;
constexpr std::size_t size = 130;
}  // namespace songRec

/// The effects a note can carry, by number.
namespace modEffect {
constexpr u8 arpeggio = 0x0;
constexpr u8 portamentoUp = 0x1, portamentoDown = 0x2;
constexpr u8 tonePortamento = 0x3;
constexpr u8 vibrato = 0x4;
constexpr u8 tonePortamentoVolumeSlide = 0x5, vibratoVolumeSlide = 0x6;
constexpr u8 setSampleOffset = 0x9;
constexpr u8 volumeSlide = 0xa;
constexpr u8 positionJump = 0xb;
constexpr u8 setVolume = 0xc;
constexpr u8 patternBreak = 0xd;
constexpr u8 extended = 0xe;    ///< which one, in the top four bits of its number
constexpr u8 retrigNote = 0x9;  ///< extended's, in those four bits
constexpr u8 setSpeed = 0xf;
}  // namespace modEffect

}  // namespace encore
