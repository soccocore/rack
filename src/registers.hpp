#pragma once

namespace registers {

enum Register { LOW, MIDDLE, UPPER, COUNT };

// Masks use the same octave-equivalent degree bits as the original quantizer.
unsigned candidates(Register reg);
unsigned selected(Register reg, unsigned chord, int root, int count, bool includeRoot);
int density(float knob, float cv, bool connected, int maximum);
// Fold the input by whole volts into the register before quantizing.
// When playable is empty, quantize the previous output to fallback instead.
int quantizeOrHold(Register reg, float input, float previous,
                   unsigned playable, unsigned fallback);

}
