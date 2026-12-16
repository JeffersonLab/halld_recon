/* ilreco (https://github.com/emcal/ilreco, MIT licence in ILRECO_LICENSE) compiled for PbWO4 crystals.
 * The library source is ilreco_c.inc (ilreco.c of commit fdcd4a1 with one fix: the chi-square position search ends on a
 * tie, "<=" at the "at min, terminate" test, so a two-point cycle across a symmetric cusp terminates). It is included
 * twice, once per material; the seed-threshold scaling is the compile-time CALOR_MATERIAL. */
#define CALOR_MATERIAL 1
#include "ilreco_c.inc"
