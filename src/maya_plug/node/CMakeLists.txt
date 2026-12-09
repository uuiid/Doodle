target_sources(doodle_maya_lib
        PUBLIC
        files_info.h
        face_map_node.h
        dna_calib_node.h
        
        PRIVATE
        files_info.cpp
        face_map_node.cpp
        dna_calib_node.cpp
        dna_calib_node_impl.h
        dna_calib_node_impl.cpp
)
