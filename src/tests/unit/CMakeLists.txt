# Unit tests of halld_recon (Catch2 v2 from JANA2, no new dependency).
#   cmake --build <build> --target halld_recon_unit_tests && ctest --test-dir <build>

add_executable(halld_recon_unit_tests
        test_main.cc
        test_SplitString.cc
        test_particleType.cc
        test_DMatrix5x5.cc
        test_DMatrixSmall.cc
        )
target_include_directories(halld_recon_unit_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../../libraries/include
        ${JANA_INCLUDE_DIRS}
        )
add_test(NAME halld_recon_unit_tests COMMAND halld_recon_unit_tests)
