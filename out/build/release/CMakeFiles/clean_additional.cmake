# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "Release")
  file(REMOVE_RECURSE
  "CMakeFiles\\engine_monitor_autogen.dir\\AutogenUsed.txt"
  "CMakeFiles\\engine_monitor_autogen.dir\\ParseCache.txt"
  "engine_monitor_autogen"
  )
endif()
