# ryzom_client_add_on_storage_test: the files an interface add-on saves, and the functions a script calls for them. It
# builds the one source file of the client it tests. The files of the tests go under the build tree.

add_test_executable(ryzom_client_add_on_storage_test
        add_on_storage.test.cpp
        ../src/interface_v3/add_on_storage.cpp
)
target_link_libraries(ryzom_client_add_on_storage_test
        PRIVATE
        NeL::gui
        NeL::misc
)
target_include_directories(ryzom_client_add_on_storage_test
        PRIVATE
        ${CMAKE_SOURCE_DIR}/ryzom/client/src
        ${CMAKE_SOURCE_DIR}/ryzom/client/src/interface_v3
        ${CMAKE_SOURCE_DIR}/nel/tools/nel_unit_test
)
target_compile_definitions(ryzom_client_add_on_storage_test
        PRIVATE
        NEL_UNIT_SCRATCH="${CMAKE_CURRENT_BINARY_DIR}/scratch/"
)
