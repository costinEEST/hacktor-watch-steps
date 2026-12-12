/*
 * Haptics: DRV2605 driver chip with a small vibration motor.
 *
 * The chip has a library of 123 ready-made effects in ROM. You pick one by
 * number and the chip plays it. The full list is in the DRV2605 datasheet,
 * section 11.2 "Waveform Library Effects List".
 */

#ifndef HACKTOR_HAPTIC_H_
#define HACKTOR_HAPTIC_H_

#include <stddef.h>
#include <stdint.h>

#define HAPTIC_CLICK        1  /* strong click */
#define HAPTIC_DOUBLE_CLICK 10
#define HAPTIC_TRIPLE_CLICK 12
#define HAPTIC_BUZZ         14 /* strong buzz, about 0.2 s */
#define HAPTIC_ALERT_750MS  15
#define HAPTIC_ALERT_1000MS 16
#define HAPTIC_EFFECT_MAX   123

/* Up to 8 effects can be chained. HAPTIC_PAUSE(ms) is a gap between effects. */
#define HAPTIC_SEQUENCE_MAX 8
#define HAPTIC_PAUSE(ms)    (0x80 | ((ms) / 10))

/* Call after display_init(): the chip is powered from the 3V3_2 rail. */
int haptic_init(void);

/* Play one ROM effect, 1..123. Returns at once; the chip does the timing. */
int haptic_play(uint8_t effect);

/* Play a chain of effects and pauses. */
int haptic_play_sequence(const uint8_t *sequence, size_t count);

int haptic_stop(void);

#endif /* HACKTOR_HAPTIC_H_ */
