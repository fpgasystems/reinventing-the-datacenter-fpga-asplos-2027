# V80 floorplan: ~200k LUT6 target
create_pblock pblock_inst_user_wrapper_0
add_cells_to_pblock [get_pblocks pblock_inst_user_wrapper_0] [get_cells -quiet [list inst_shell/inst_dynamic/inst_user_wrapper_0]]
resize_pblock [get_pblocks pblock_inst_user_wrapper_0] -add {CLOCKREGION_X9Y0:CLOCKREGION_X12Y0 CLOCKREGION_X5Y1:CLOCKREGION_X9Y1 CLOCKREGION_X5Y2:CLOCKREGION_X7Y2}
set_property SNAPPING_MODE ON [get_pblocks pblock_inst_user_wrapper_0]
set_property IS_SOFT FALSE [get_pblocks pblock_inst_user_wrapper_0]
