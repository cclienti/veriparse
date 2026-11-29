########################################
### Global options
########################################

cmake_minimum_required (VERSION 3.15...3.27)
project (veridump)


########################################
### Source Files
########################################

file (GLOB source_files
  src/main.cpp
  ../common/tool_output.cpp)


########################################
### Executable generation
########################################

add_executable (veridump ${source_files})
target_include_directories (veridump PRIVATE ../common)
target_link_libraries (veridump veriparse_static)
target_link_libraries (veridump Boost::program_options Boost::filesystem)

install (TARGETS veridump RUNTIME DESTINATION bin)
