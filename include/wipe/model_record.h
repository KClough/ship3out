#ifndef WIPE_MODEL_RECORD_H
#define WIPE_MODEL_RECORD_H
#include <stdint.h>

/* Byte layout shared by the native model loader, renderer, and scene link. */
static const uint8_t ship_model_stride[9] = {0,12,24,12,24,20,28,24,36};
static const uint8_t ship_model_indices[9] = {0,4,16,4,16,4,12,4,16};
#endif
