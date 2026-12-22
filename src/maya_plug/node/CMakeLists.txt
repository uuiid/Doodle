target_sources(doodle_maya_lib
        PUBLIC
        files_info.h
        dna_calib_node.h
        viewport_title_node.h
        viewport_title_draw_override.h
        
        PRIVATE
        files_info.cpp
        dna_calib_node.cpp
        dna_calib_node_impl.h
        dna_calib_node_impl.cpp
        viewport_title_node.cpp
        viewport_title_draw_override.cpp
)
