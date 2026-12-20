add_executable(dltool main.cpp)
target_link_libraries(dltool PRIVATE odl::importer odl::data odl::formats odl_warnings)
