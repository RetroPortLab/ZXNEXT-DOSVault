// NEXTDOSVAULT: Fade to Black's songs (XMI) for the music of next_music.c.
// An XMI file's song is made into a MIDI file of one track, in memory: XMI's
// notes have their length with them, and the notes' ends become events of
// their own.  XMI's clock runs at 120 ticks a second: the MIDI file has 60
// ticks a beat at 120 beats a minute.
//
// This stands in for f2bgl's xmiplayer.cpp (WildMidi, FluidSynth), whose
// XmiParser it follows.
// GPL-2.0 or later
#include "util.h"
#include "xmiplayer.h"
#include "next_f2b.h"

namespace {

struct Event {
	uint32_t time;
	uint16_t order;         // (the notes' ends first, then as they came)
	uint8_t cmd, a, b;
};

int compareEvents(const void *p1, const void *p2) {
	const Event *e1 = (const Event *)p1, *e2 = (const Event *)p2;
	if (e1->time != e2->time) {
		return e1->time < e2->time ? -1 : 1;
	}
	return e1->order - e2->order;
}

uint32_t vlq(const uint8_t *d, int *at, int end) {
	uint32_t v = 0;
	for (int i = 0; i < 4 && *at < end; ++i) {
		const int b = d[(*at)++];
		v = (v << 7) | (b & 0x7F);
		if (!(b & 0x80)) {
			break;
		}
	}
	return v;
}

// the song's events, in time order; 0 if it has none
Event *readEvnt(const uint8_t *d, int at, int end, int *count) {
	int n = 0, room = 1024;
	uint32_t ticks = 0;
	Event *ev = (Event *)malloc(room * sizeof(Event));
	while (ev && at < end) {
		int b = d[at++];
		while (!(b & 0x80)) {           // a pause: the sum of these bytes
			ticks += b;
			if (at >= end) {
				goto done;
			}
			b = d[at++];
		}
		if (n + 2 > room) {
			room *= 2;
			Event *more = (Event *)realloc(ev, room * sizeof(Event));
			if (!more) {
				break;
			}
			ev = more;
		}
		Event *e = &ev[n];
		e->time = ticks;
		e->order = (uint16_t)(n < 0xFFFF ? n + 1 : 0xFFFF);
		e->cmd = b;
		e->a = e->b = 0;
		switch (b & 0xF0) {
		case 0x90:
			e->a = d[at++];
			e->b = d[at++];
			++n;
			{
				uint32_t len = vlq(d, &at, end);
				if (len == 0) {
					len = 1;        // (its end after it, not before)
				}
				Event *off = &ev[n++];
				off->time = ticks + len;
				off->order = 0;
				off->cmd = 0x80 | (b & 15);
				off->a = e->a;
				off->b = 0;
			}
			break;
		case 0x80: case 0xA0: case 0xB0: case 0xE0:
			e->a = d[at++];
			e->b = d[at++];
			++n;
			break;
		case 0xC0: case 0xD0:
			e->a = d[at++];
			++n;
			break;
		default:
			if (b == 0xFF) {
				const int type = d[at++];
				uint32_t len = vlq(d, &at, end);
				if (len == 0) {
					len = 1;        // (its end after it, not before)
				}
				if (type == 0x2F) {
					goto done;
				}
				at += len;              // (XMI keeps its own tempo: these go)
			} else if (b == 0xF0 || b == 0xF7) {
				at += vlq(d, &at, end);
			} else {
				goto done;
			}
			break;
		}
	}
done:
	if (ev) {
		qsort(ev, n, sizeof(Event), compareEvents);
	}
	*count = n;
	return ev;
}

int putVlq(uint8_t *p, uint32_t v) {
	uint8_t t[5];
	int k = 0;
	t[k++] = v & 0x7F;
	while (v >>= 7) {
		t[k++] = 0x80 | (v & 0x7F);
	}
	for (int i = 0; i < k; ++i) {
		p[i] = t[k - 1 - i];
	}
	return k;
}

// the song as a MIDI file, made with malloc
uint8_t *makeMidi(const uint8_t *d, int size, int *len) {
	int at = -1;
	for (int i = 0; i + 8 <= size; ++i) {
		if (memcmp(d + i, "EVNT", 4) == 0) {
			at = i;
			break;
		}
	}
	if (at < 0) {
		return 0;
	}
	const int end = MIN(size, at + 8 + (int)READ_BE_UINT32(d + at + 4));
	int n;
	Event *ev = readEvnt(d, at + 8, end, &n);
	if (!ev) {
		return 0;
	}
	uint8_t *m = (uint8_t *)malloc(22 + 7 + n * 8 + 4);
	if (m) {
		static const uint8_t head[] = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 60, 'M', 'T', 'r', 'k' };
		memcpy(m, head, sizeof(head));
		uint8_t *p = m + 22;
		static const uint8_t tempo[] = { 0, 0xFF, 0x51, 3, 0x07, 0xA1, 0x20 };      // 500000 us a beat
		memcpy(p, tempo, sizeof(tempo));
		p += sizeof(tempo);
		uint32_t t = 0;
		for (int i = 0; i < n; ++i) {
			p += putVlq(p, ev[i].time - t);
			t = ev[i].time;
			*p++ = ev[i].cmd;
			*p++ = ev[i].a;
			if ((ev[i].cmd & 0xE0) != 0xC0) {
				*p++ = ev[i].b;
			}
		}
		*p++ = 0; *p++ = 0xFF; *p++ = 0x2F; *p++ = 0;
		const uint32_t trk = p - (m + 22);
		m[18] = trk >> 24; m[19] = trk >> 16; m[20] = trk >> 8; m[21] = trk;
		*len = p - m;
	}
	free(ev);
	return m;
}

// what the game last asked for (under the mixer's lock, so only kept here)
uint8_t *wanted;
int wantedSize;
bool changed;

struct XmiPlayer_Next : XmiPlayer {
	void setRate(int rate) {}
	void setVolume(int volume) {
		f2b_music_volume(volume);
	}
	void load(const uint8_t *data, int size) {
		free(wanted);
		wanted = (uint8_t *)malloc(size);
		if (wanted) {
			memcpy(wanted, data, size);
		}
		wantedSize = size;
		changed = true;
	}
	void unload() {
		free(wanted);
		wanted = 0;
		changed = true;
	}
	void readSamples(int16_t *buf, int len) {}
};

}

void f2b_xmi_poll(void) {
	if (!changed) {
		return;
	}
	const uint32_t s = irq_off();
	uint8_t *d = wanted;
	const int size = wantedSize;
	wanted = 0;
	changed = false;
	irq_back(s);
	if (!d) {
		f2b_music_stop();
		return;
	}
	int len;
	uint8_t *m = makeMidi(d, size, &len);
	free(d);
	if (m) {
		f2b_music_play(m, len);
	} else {
		f2b_music_stop();
	}
}

XmiPlayer *XmiPlayer_WildMidi_create(Resource *res) {
	return new XmiPlayer_Next;
}

XmiPlayer *XmiPlayer_FluidSynth_create(const char *sf2) {
	return new XmiPlayer_Next;
}
