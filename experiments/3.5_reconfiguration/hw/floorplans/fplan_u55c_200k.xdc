# U55C floorplan: ~200k LUT6 target
create_pblock pblock_inst_user_wrapper_0
add_cells_to_pblock [get_pblocks pblock_inst_user_wrapper_0] [get_cells -quiet [list inst_shell/inst_dynamic/inst_user_wrapper_0]]
resize_pblock [get_pblocks pblock_inst_user_wrapper_0] -add {CLOCKREGION_X0Y0:CLOCKREGION_X4Y2}
set_property SNAPPING_MODE ON [get_pblocks pblock_inst_user_wrapper_0]
set_property IS_SOFT FALSE [get_pblocks pblock_inst_user_wrapper_0]

# Exclude static shell sites with fixed LOC constraints that fall inside this pblock area
resize_pblock [get_pblocks pblock_inst_user_wrapper_0] -remove {IOB_X0Y97}
