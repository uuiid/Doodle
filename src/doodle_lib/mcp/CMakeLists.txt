target_sources(
        doodle_lib
        PUBLIC
        mcp_types.h
        mcp_server.h
        mcp_tool.h
        tool_registry.h
        tool_argument.h
        tool_schema.h

        PRIVATE
        mcp_server.cpp
        tool_registry.cpp
        tool_argument.cpp
        tool_schema.cpp
)

add_subdirectory(tools)
