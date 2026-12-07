#pragma once
// slowphaseOS animated boot logo (~3 s, any key skips). Draws into a 4-bit sprite
// (about 16 KB, freed afterwards) so frames never flicker. If the sprite cannot be
// allocated the logo is simply skipped.
void slowphaseBootLogo();
