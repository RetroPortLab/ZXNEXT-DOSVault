// NEXTDOSVAULT (0.36): the span engine for the Doom family (span_doom.h)
#include "span_doom.h"
int sd_on, sd_busy, sd_mode, sd_width;

void sd_init(int screenwidth)
{
	sd_width = screenwidth;
	sd_on = ng_span_there() && (NG_SP(0) & NG_SP_HAS_DOOM) && !ng_arg("nospan", 0);
	sd_busy = 0;
	sd_mode = 0;
	if (sd_on) { NG_SP_MASK = 0xFFFFFFFFu; NG_SP_STRIDE = 0; NG_SP_CMAP = 0; }
}
