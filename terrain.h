// The terrain scene: records its passes for each output image of vk.h.
#pragma once
#include <stdint.h>

void terrain_open(void);                    // loads the heights, once per device
void terrain_open_outputs(uint32_t w, uint32_t h);
void terrain_close_outputs(void);           // the compositor keeps showing the last frame
void terrain_set_time(uint32_t output, double seconds);   // for the next submission of this output
