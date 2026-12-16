/* ilreco (https://github.com/emcal/ilreco, MIT licence in ILRECO_LICENSE) compiled for lead glass.
 * The library source is ilreco_c.inc (ilreco.c of commit fdcd4a1 with one fix: the chi-square position search ends on a
 * tie, "<=" at the "at min, terminate" test, so a two-point cycle across a symmetric cusp terminates). It is included
 * twice, once per material; the seed-threshold scaling is the compile-time CALOR_MATERIAL. */
#define CALOR_MATERIAL 2
#define ilreco_config_create ilreco_lg_config_create
#define ilreco_config_destroy ilreco_lg_config_destroy
#define ilreco_config_load_ll_profiles ilreco_lg_config_load_ll_profiles
#define ilreco_config_set_method ilreco_lg_config_set_method
#define ilreco_config_set_split ilreco_lg_config_set_split
#define ilreco_config_set_split_threshold ilreco_lg_config_set_split_threshold
#define ilreco_config_set_cell_mask ilreco_lg_config_set_cell_mask
#define ilreco_config_set_zcal ilreco_lg_config_set_zcal
#define ilreco_config_set_seed_threshold ilreco_lg_config_set_seed_threshold
#define ilreco_config_set_hole_classification ilreco_lg_config_set_hole_classification
#define ilreco_workspace_create ilreco_lg_workspace_create
#define ilreco_workspace_destroy ilreco_lg_workspace_destroy
#define ilreco_reconstruct ilreco_lg_reconstruct
#include "ilreco_c.inc"
