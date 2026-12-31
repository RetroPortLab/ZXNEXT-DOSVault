// NEXT: -O2
// The game's sound driver: see MusicDriver.h.
#include "engine/audio/MusicDriver.h"

#include <algorithm>

#include "engine/data/ModFile.h"

namespace encore {
namespace {

constexpr u16 kPeriods[16 * 36] = {
#include "engine/audio/DriverPeriods.inc"
};

/// The vibrato's wave (ds:69e2): half a sine, thirty-two steps; the other half is the same
/// below nought, which the top bit of the place in the wave says.
constexpr u8 kSine[32] = {0x00, 0x18, 0x31, 0x4a, 0x61, 0x78, 0x8d, 0xa1, 0xb4, 0xc5, 0xd4, 0xe0, 0xeb, 0xf4, 0xfa, 0xfd,
                          0xff, 0xfd, 0xfa, 0xf4, 0xeb, 0xe0, 0xd4, 0xc5, 0xb4, 0xa1, 0x8d, 0x78, 0x61, 0x4a, 0x31, 0x18};

/// The Amiga's clock, as the driver has it (cs:1001): a period is so many of its beats.
constexpr u32 kClock = 0x361f0f;

/// A module of 31 samples, as the driver tells one (cs:077a): the sum of its mark's two
/// words, "M.K." or "FLT4".
constexpr u16 kMarkMK = 0x5c98, kMarkFLT4 = 0x809a;

u16 big(ByteView b, std::size_t at) { return static_cast<u16>((b[at] << 8) | b[at + 1]); }

}  // namespace

/// cs:071f: the module read in. Its notes are kept three bytes each: the note as a number
/// (1 to 36, found by its period in the first row of the table; a period that is not there
/// loses the whole note), the sample, the effect and its number.
bool MusicDriver::load(ByteView mod) {
  Held held;
  loaded_ = false;
  if (mod.size() < modRec::patterns) return false;
  // "M.K." and "FLT4" say thirty-one samples, lengths of loops in words (cs:077a)
  const u16 mark = static_cast<u16>((mod[modRec::mark] | (mod[modRec::mark + 1] << 8)) +
                                    (mod[modRec::mark + 2] | (mod[modRec::mark + 3] << 8)));
  const bool modern = mark == kMarkMK || mark == kMarkFLT4;
  const std::size_t count = modern ? 31 : 15;
  const std::size_t header = modRec::samples + count * sampleRec::size;
  if (mod.size() < header + songRec::size + (modern ? 4u : 0)) return false;
  length_ = mod[header + songRec::length];
  restart_ = mod[header + songRec::restart] & 0x7f;
  if (restart_ >= length_) restart_ = 0;
  u8 patterns = 0;
  for (std::size_t i = 0; i < 128; ++i) {
    order_[i] = mod[header + songRec::order + i];
    patterns = std::max(patterns, order_[i]);
  }
  ++patterns;
  const std::size_t notes = header + songRec::size + (modern ? 4u : 0);
  if (mod.size() < notes + std::size_t{patterns} * 1024u) return false;
  cells_.assign(std::size_t{patterns} * 0x300, 0);
  for (std::size_t i = 0; i < std::size_t{patterns} * 0x100; ++i) {
    const u8* in = &mod[notes + i * 4u];
    const u16 period = static_cast<u16>(((in[0] & 0x0f) << 8) | in[noteRec::periodLow]);
    u8 note = 0;
    bool known = period == 0;
    for (u8 n = 0; n < 36 && !known; ++n)
      if (kPeriods[n] == period) {
        note = static_cast<u8>(n + 1);
        known = true;
      }
    if (!known) continue;
    const u8 sample = static_cast<u8>(((in[0] & 0xf0) | (in[noteRec::effect] >> 4)) & 0x1f);
    u8* out = &cells_[i * 3];
    out[0] = static_cast<u8>(note | (sample << 6));
    out[1] = static_cast<u8>((sample >> 2) | ((in[noteRec::effect] & 0x0f) << 3));  // (the word's high byte)
    out[2] = in[noteRec::param];
  }
  // the samples (cs:0964)
  samples_.fill(Sample{});
  std::size_t at = notes + std::size_t{patterns} * 1024u;
  for (std::size_t s = 0; s < count; ++s) {
    const std::size_t h = modRec::samples + s * sampleRec::size;
    Sample& out = samples_[s];
    const u16 length = static_cast<u16>(big(mod, h + sampleRec::length) << 1);
    if (length < 3) continue;  // (nothing: it is left a silent byte)
    out.table = static_cast<u16>((mod[h + sampleRec::finetune] & 0x0f) * 36);
    out.volume = mod[h + sampleRec::volume];
    u16 loopStart = big(mod, h + sampleRec::loopStart), loopLength = big(mod, h + sampleRec::loopLength);
    if (modern) {
      loopStart = static_cast<u16>(loopStart << 1);
      loopLength = static_cast<u16>(loopLength << 1);
    }
    if (loopLength == 0) loopLength = 1;
    out.length = length;
    out.loopStart = loopStart;
    out.loopEnd = static_cast<u16>(loopStart + loopLength);
    out.data = at < mod.size() ? reinterpret_cast<const i8*>(&mod[at]) : nullptr;
    // (never past the end of the file, which the driver would not have minded)
    const std::size_t left = at < mod.size() ? mod.size() - at : 0;
    if (out.length > left) out.length = static_cast<u16>(left);
    if (out.loopEnd > left) out.loopEnd = static_cast<u16>(left);
    at += length;
  }
  position_ = 0;
  rowAt_ = std::size_t{order_[0]} * 0x300;
  pendingRow_ = 0;
  speed_ = 6;
  ticksLeft_ = 1;
  ch_.fill(Channel{});
  cut_ = Channel{};
  askedOut_ = askedIn_;
  loaded_ = true;
  return true;
}

u32 MusicDriver::stepFor(int period) const {
  if (period <= 0) return 0;
  const u32 perSecond = kClock / static_cast<u32>(period);  // whole sample bytes a second, as the driver's first division
  return (perSecond << 13) / (static_cast<u32>(kRate) >> 3);
}

int MusicDriver::periodAt(u16 index) const { return index < std::size(kPeriods) ? kPeriods[index] : 113; }

/// int66::start (cs:061a), as far as the music goes: it goes on from where it was, the next
/// row at the next tick.
u8 MusicDriver::start() {
  Held held;
  playing_ = loaded_;
  if (std::exchange(held_, false)) return 0;
  ticksLeft_ = 1;
  return 0;
}

/// int66::stop (cs:023c, cs:1417): the card is stopped and every channel falls silent.
void MusicDriver::stop() {
  Held held;
  playing_ = false;
  if (holdOnStop) {  // this version's pause: everything as it is, to go on from
    held_ = true;
    return;
  }
  for (Channel& c : ch_) {
    c.volume = 0;
    c.end = c.loopStart = c.loops = c.position = 0;
  }
  cut_ = Channel{};
}

/// int66::setMasterVolume (cs:02f8).
void MusicDriver::volume(u16 level) {
  Held held;
  // cs:1584: the level goes to the sound card's own mixer as a byte, 0x100 becoming its 0xff:
  // so 0x100 is all of it, which is what the game sends when it is not fading
  master_ = static_cast<u8>(level - (level >> 8));
}

/// int66::jump (cs:0201): the place to go to once the row now due has been played. The
/// answer is the place the music was at.
u8 MusicDriver::jump(u16 position) {
  Held held;
  const u16 was = position_;
  position_ = static_cast<u16>(position - 1);
  pendingRow_ = 1;
  placed_ = true;
  ticksLeft_ = 1;
  return static_cast<u8>(was);
}

/// int66::playSfx (cs:01db): a note on a channel, with a volume if one is given.
/// (Here it waits for the next of the sound: render.)
void MusicDriver::effect(u8 sample, u8 note, u8 volume, u8 channel) {
  Held held;
  if (!loaded_ || channel < 1 || channel > 4) return;
  if (askedIn_ - askedOut_ < kAsked) asked_[askedIn_++ % kAsked] = {sample, note, volume, channel};
}

/// The driver's own note on the channel; what it would cut off, if it was another effect still
/// sounding, plays on to its end on a voice of its own. The same effect again starts over, as
/// in the original: a bonus counted, a bumper hit and hit again, would otherwise pile up.
void MusicDriver::startEffect(const Asked& a) {
  Channel& c = ch_[a.channel - 1u];
  const bool sounding = c.data && c.position < c.end && c.loops <= 2;  // (one that loops would never end)
  const bool another = a.sample != 0 && a.sample <= 31 && c.data != samples_[a.sample - 1u].data;
  if (another && a.note != 0 && c.byEffect && sounding) {
    cut_ = c;
    cutLeft_ = a.channel <= 2;
  }
  trigger(c, a.sample, a.note, a.volume ? modEffect::setVolume : 0, a.volume);
  c.byEffect = true;
}

/// cs:0e3e: a note begins, or an effect on the one that plays.
void MusicDriver::trigger(Channel& c, u8 sample, u8 note, u8 effect, u8 param) {
  if (effect != modEffect::tonePortamento && effect != modEffect::tonePortamentoVolumeSlide) {
    if (sample != 0 && sample <= 31) {  // cs:1026
      const Sample& s = samples_[sample - 1u];
      c.data = s.data;
      c.volume = static_cast<u16>(s.volume << 8);
      c.table = s.table;
      c.loopStart = s.loopStart;
      c.offset = 0;
      c.loops = s.loopEnd;
      c.end = s.loopEnd;
      if (static_cast<u16>(s.loopEnd - s.loopStart) <= 2) {
        c.loops = 1;
        c.end = s.length;
      }
    }
    if (note != 0) {  // cs:0fe4
      c.note = static_cast<u16>(c.table + note - 1);
      c.period = static_cast<i16>(periodAt(c.note));
      c.step = stepFor(c.period);
      c.position = c.offset;
      c.started = true;
      c.vibratoAt = 0;
    }
  }
  // cs:107b
  if (c.vibrated) c.step = stepFor(c.period);
  c.vibrated = false;
  c.tick = Channel::Tick::None;
  switch (effect & 0x0f) {
    case modEffect::arpeggio:  // the note and two above it in turn
      if (param == 0) break;
      c.arpeggio1 = stepFor(periodAt(static_cast<u16>(c.note + (param >> 4))));
      c.arpeggio2 = stepFor(periodAt(static_cast<u16>(c.note + (param & 0x0f))));
      c.tick = Channel::Tick::Arpeggio;
      break;
    case modEffect::portamentoUp:  // the pitch slides up
      c.target = 0x71;
      c.portamento = static_cast<i16>(-param);
      c.tick = Channel::Tick::Portamento;
      break;
    case modEffect::portamentoDown:  // or down
      c.target = 0x358;
      c.portamento = param;
      c.tick = Channel::Tick::Portamento;
      break;
    case modEffect::tonePortamento:  // or to the note named
      if (param != 0) c.portamento = param;
      if (note != 0) {
        c.note = static_cast<u16>(c.table + note - 1);
        c.target = static_cast<i16>(periodAt(c.note));
        if (sample != 0 && sample <= 31) c.volume = static_cast<u16>(samples_[sample - 1u].volume << 8);
      }
      if (c.period >= c.target) c.portamento = static_cast<i16>(-c.portamento);
      c.tick = Channel::Tick::Portamento;
      break;
    case modEffect::vibrato:
      c.vibrated = true;
      if (param & 0xf0) c.vibratoSpeed = static_cast<u8>((param & 0xf0) >> 2);
      if (param & 0x0f) c.vibratoDepth = param & 0x0f;
      c.tick = Channel::Tick::Vibrato;
      break;
    case modEffect::vibratoVolumeSlide:
      c.tick = Channel::Tick::VibratoSlide;
      c.slide = static_cast<i16>(((param >> 4) ? (param >> 4) : -(param & 0x0f)) * 256);
      break;
    case modEffect::setSampleOffset:  // from further into the sample
      c.offset = static_cast<u16>(param << 8);
      if (rowSample_ != 0) {
        c.position = c.offset;
        c.started = true;
      }
      break;
    case modEffect::volumeSlide:
      c.tick = Channel::Tick::Slide;
      c.slide = static_cast<i16>(((param >> 4) ? (param >> 4) : -(param & 0x0f)) * 256);
      break;
    case modEffect::positionJump:  // the music jumps: the table is asked where to (cs:12c0)
      if (pendingRow_ != 0) break;
      position_ = static_cast<u16>((position_ & 0xff00) | (conductor ? conductor->jump(param) : param));
      --position_;
      pendingRow_ = 1;
      placed_ = true;
      break;
    case modEffect::setVolume:
      c.volume = static_cast<u16>(std::min<u8>(param, 0x40) << 8);
      break;
    case modEffect::patternBreak:  // on to the next pattern, at a row of it
      pendingRow_ = static_cast<u8>(param + 1);
      break;
    case modEffect::extended:
      if ((param >> 4) != modEffect::retrigNote) break;
      c.retrigger = c.retriggerLeft = param & 0x0f;
      c.tick = Channel::Tick::Retrigger;
      break;
    case modEffect::setSpeed:  // so many ticks to a row, whatever the number
      speed_ = ticksLeft_ = param;
      break;
    default:
      break;
  }
}

void MusicDriver::vibrato(Channel& c) {  // cs:121c
  c.vibratoAt = static_cast<u8>(c.vibratoAt + c.vibratoSpeed);
  int by = (kSine[(c.vibratoAt >> 2) & 0x1f] * c.vibratoDepth) >> 7;
  if (c.vibratoAt & 0x80) by = -by;
  c.step = stepFor(c.period + by);
}

void MusicDriver::slideVolume(Channel& c) {  // cs:129e
  const int v = c.volume + c.slide;
  c.volume = static_cast<u16>(std::clamp(v, 0, 0x4000));
}

void MusicDriver::everyTick(Channel& c) {
  switch (c.tick) {
    case Channel::Tick::Arpeggio: {  // cs:1118
      const u32 now = c.step;
      c.step = c.arpeggio2;
      c.arpeggio2 = c.arpeggio1;
      c.arpeggio1 = now;
      break;
    }
    case Channel::Tick::Portamento: {  // cs:11a5
      if (c.target == 0) break;
      int p = c.period + c.portamento;
      if (c.portamento >= 0 ? p >= c.target : p <= c.target) p = c.target;
      c.period = static_cast<i16>(p);
      c.step = c.arpeggio1 = c.arpeggio2 = stepFor(p);
      break;
    }
    case Channel::Tick::Vibrato:
      vibrato(c);
      break;
    case Channel::Tick::VibratoSlide:
      vibrato(c);
      slideVolume(c);
      break;
    case Channel::Tick::Slide:
      slideVolume(c);
      break;
    case Channel::Tick::Retrigger:  // cs:131d
      if (--c.retriggerLeft == 0) {
        c.retriggerLeft = c.retrigger;
        c.position = 0;
      }
      break;
    case Channel::Tick::None:
      break;
  }
}

/// cs:0dac: a row's four notes, and then on to the next row, or to wherever a jump says.
void MusicDriver::playRow() {
  if (cells_.empty()) return;
  for (std::size_t n = 0; n < 4; ++n) {
    const u8* cell = &cells_[(rowAt_ + n * 3) % cells_.size()];
    const u16 packed = static_cast<u16>(cell[0] | (cell[1] << 8));
    rowSample_ = static_cast<u8>((packed >> 6) & 0x1f);
    trigger(ch_[n], rowSample_, static_cast<u8>(packed & 0x3f), static_cast<u8>((packed >> 11) & 0x0f), cell[2]);
    if (rowSample_ != 0 || (packed & 0x3f) != 0) ch_[n].byEffect = false;  // the music's own note now
  }
  if (pendingRow_ == 0) {
    rowAt_ += 12;
    if (rowAt_ % 0x300 != 0) return;
  }
  ++position_;
  while (position_ >= length_) {
    position_ = restart_;
    if (restart_ >= length_) break;
  }
  if (conductor && !placed_) position_ = conductor->next(static_cast<u8>(position_));
  placed_ = false;
  const u8 row = pendingRow_ ? static_cast<u8>(pendingRow_ - 1) : 0;
  rowAt_ = std::size_t{order_[position_ & 0x7f]} * 0x300 + static_cast<u8>(row << 2) * unsigned{3};
  pendingRow_ = 0;
}

/// cs:0d20: a fiftieth of a second.
void MusicDriver::tick() {
  if (--ticksLeft_ != 0) {
    for (Channel& c : ch_) everyTick(c);
    return;
  }
  ticksLeft_ = speed_;
  playRow();
}

/// One voice: read between its bytes, its loudness eased over a millisecond rather than
/// clicking, and heard mostly on its own side and a little on the other.
void MusicDriver::mixVoice(Channel& c, bool leftSide, int* left, int* right, int frames) {
  if (!c.data) return;
  const i8* const data = c.data;
  const u32 end = c.end;
  const bool loops = c.loops > 2 && c.end > c.loopStart;
  const int after = loops ? data[c.loopStart] : 0;  // what comes after the last byte
  const int wanted = ((c.volume >> 8) * master_) << 8;  // up to 64 * 255, in 256ths
  if (c.started) {
    c.started = false;
    c.level = 0;
  }
  int level = c.level;
  u32 at = c.position, fraction = c.fraction;
  const u32 step = c.step;
  int* const near = leftSide ? left : right;
  int* const far = leftSide ? right : left;
  for (int i = 0; i < frames; ++i) {
    if (at >= end) {
      if (!loops) break;  // it has played out
      at = at - end + c.loopStart;
      if (at >= end) at = c.loopStart;
    }
    const int a = data[at], b = at + 1 < end ? data[at + 1] : after;
    level += (wanted - level) >> 5;
    const int s = ((a << 8) + (((b - a) * static_cast<int>(fraction >> 8)))) * (level >> 12) >> 8;  // 128 * 1020
    near[i] += s * 7;
    far[i] += s;
    fraction += step;
    at += fraction >> 16;
    fraction &= 0xffff;
  }
  c.level = level;
  c.position = static_cast<u16>(at > 0xffff ? 0xffff : at);
  c.fraction = static_cast<u16>(fraction);
}

void MusicDriver::render(int* left, int* right) {
  for (int i = 0; i < kChunk; ++i) left[i] = right[i] = 0;
  for (; askedOut_ != askedIn_; ++askedOut_) startEffect(asked_[askedOut_ % kAsked]);
  // stopped, or held by this version's pause: nothing sounds, and nothing moves on
  if (!loaded_ || !playing_ || held_) return;
  for (int done = 0; done < kChunk;) {
    if (tickFrames_ <= 0) {
      if (conductor) {
        if (const int place = conductor->interrupt(); place >= 0) {
          // int66::jump lets the row now due be played first, and goes to the new place
          // after it: with six ticks to a row, an eighth of a second later. Here the new
          // place's first row is the one played at this tick, so a jingle is heard at once.
          position_ = static_cast<u16>(place);
          while (position_ >= length_ && length_ != 0) position_ = restart_ < length_ ? restart_ : 0;
          rowAt_ = std::size_t{order_[position_ & 0x7f]} * 0x300;
          pendingRow_ = 0;
          placed_ = false;
          ticksLeft_ = 1;
        }
      }
      tick();
      tickFrames_ += kRate / 50;
    }
    const int n = std::min(kChunk - done, tickFrames_);
    for (int v = 0; v < 4; ++v) mixVoice(ch_[static_cast<std::size_t>(v)], v < 2, left + done, right + done, n);
    if (cut_.data) {
      mixVoice(cut_, cutLeft_, left + done, right + done, n);
      if (cut_.position >= cut_.end) cut_.data = nullptr;
    }
    done += n;
    tickFrames_ -= n;
  }
}

}  // namespace encore
