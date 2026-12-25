# Unit tests of halld_recon (Catch2 v2 from JANA2, no new dependency).
#   cmake --build <build> --target halld_recon_unit_tests && ctest --test-dir <build>

set(HALLD_RECON_LIBRARIES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../libraries)

add_executable(halld_recon_unit_tests
        test_main.cc
        test_SplitString.cc
        test_particleType.cc
        test_DMatrix5x5.cc
        test_DMatrixSmall.cc
        test_DCoordinateSystem.cc
        test_DMagneticFieldMap.cc
        # library sources under test that need no calibration database, geometry or map file
        ${HALLD_RECON_LIBRARIES_DIR}/HDGEOMETRY/DMagneticFieldMapConst.cc
        ${HALLD_RECON_LIBRARIES_DIR}/HDGEOMETRY/DMagneticFieldMapNoField.cc
        )
target_include_directories(halld_recon_unit_tests PRIVATE
        ${HALLD_RECON_LIBRARIES_DIR}/include
        ${HALLD_RECON_LIBRARIES_DIR}/HDGEOMETRY
        ${JANA_INCLUDE_DIRS}
        ${ROOT_INCLUDE_DIRS}
        )
target_link_libraries(halld_recon_unit_tests PRIVATE
        ${JANA_LIBRARIES} ${ROOT_LIBRARIES} Threads::Threads ${CMAKE_DL_LIBS})
add_test(NAME halld_recon_unit_tests COMMAND halld_recon_unit_tests)
