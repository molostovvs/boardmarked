// The terrain scene: records its passes for each output image of vk.h.
#pragma once
#include <stdint.h>

void terrain_open(void);                          // pipelines, once per device
void terrain_start(uint32_t w, uint32_t h);       // loads the heights and opens the outputs
void terrain_stop(void);                          // frees all images; the compositor keeps showing the last frame
void terrain_set_time(uint32_t output, double seconds);   // for the next submission of this output
