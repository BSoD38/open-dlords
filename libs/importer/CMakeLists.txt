add_library(odl_importer
    src/import.cpp
    src/item_decoding.cpp
    src/item_extraction.cpp
    src/pe_image.cpp
    src/x86_machine.cpp
)
add_library(odl::importer ALIAS odl_importer)

target_include_directories(odl_importer PUBLIC include)
target_link_libraries(odl_importer PUBLIC odl::data odl::formats PRIVATE odl_warnings)
