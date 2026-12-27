# mod-individual-progression

Fork of [mod-individual-progression](https://github.com/ZhengPeiRu21/mod-individual-progression) by ZhengPeiRu21, which takes each character through the original game, The Burning Crusade, and Wrath of the Lich King in order, gated by each era's final raids. This fork makes progression opt-in per character.

<!-- screenshot: The same spot seen by a progression character and a free character (docs/mod-individual-progression.png) -->

- Characters that did not choose Progression play the finished 3.3.5a world, with no locks.
- Creature and item numbers stay at their 3.3.5a values.
- Optional eras show progression characters the older world's creature placements.
- `.ip mode` shows or sets a character's mode.

## Install

Clone into your AzerothCore source: `git clone https://github.com/Tofu-Worldview-AzerothCore/mod-tofu-individual-progression modules/mod-individual-progression`, re-run CMake, and rebuild. Copy `conf/individualProgression.conf.dist` to `individualProgression.conf`.

Requires the Tofu Worldview fork of mod-challenge-modes, where players choose Progression. Eras need era spawn SQL that this repo does not ship.

License: MIT. Maintained for [Tofu Worldview](https://github.com/Tofu-Worldview-AzerothCore).
