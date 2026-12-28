target_sources(
        doodle_lib
        PUBLIC
        mcp_types.h
        mcp_server.h
        mcp_tool.h
        tool_registry.h
        query_tools.h

        PRIVATE
        mcp_server.cpp
        tool_registry.cpp
        query_tools.cpp
)
