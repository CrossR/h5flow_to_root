cmake_minimum_required(VERSION 3.14)
project(H5ReaderTest C CXX)

# Force C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Force to Release build type if not specified
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()

# Find the HDF5 library...
find_package(HDF5 REQUIRED COMPONENTS C)

# Is ROOT installed? If so, we can write ROOT files.
# This has to come before any targets, as ROOT sets the C++ standard to use.
find_package(ROOT QUIET)
if (ROOT_FOUND)
	message(STATUS "ROOT found: ${ROOT_VERSION}")
	include(${ROOT_USE_FILE})
else()
	message(WARNING "ROOT not found. ROOT-dependent features will be disabled.")
endif()

# Add the HighFive library
add_subdirectory(highfive)

# Add the HepEVD library
add_subdirectory(HepEVD)

# Run the HepEVD setup script to configure the library
# This is just a case of running HepEVD/get_extern_deps.sh to download the
# required runtime dependencies for HepEVD. The script will download the
# dependencies and place them in the HepEVD/extern directory.
set(HEPEVD_SETUP_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/HepEVD/get_extern_deps.sh)

# If we are missing the external dependency, run the setup script.
if (NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/HepEVD/include/extern/httplib.h)
	add_custom_target(hep_evd_setup
		COMMAND bash ${HEPEVD_SETUP_SCRIPT}
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/HepEVD
		COMMENT "Fetching HepEVD external dependencies"
	)
	message(WARNING
		"HepEVD extern dependencies do not appear to be present. "
		"Run: cmake --build <build_dir> --target hep_evd_setup"
	)
endif()

# Then, build the LZF code into its own library, so that we can link against it.
# Done this way to treat the code as SYSTEM files, so we aren't getting warnings etc.
add_library(h5lzf STATIC
	src/lzf/lzf_c.c
	src/lzf/lzf_d.c
	src/lzf/lzf_filter.c
)
set_target_properties(h5lzf PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(h5lzf SYSTEM PUBLIC src/lzf)
target_link_libraries(h5lzf PRIVATE hdf5::hdf5)
target_compile_options(h5lzf PRIVATE -w)

# The reader library, usable from other projects.
add_library(ndlar_hdf5_reader SHARED
	src/interface.cpp
	src/hdf5/types.cpp
	src/hdf5/collector.cpp
)
target_link_libraries(ndlar_hdf5_reader
	PRIVATE HighFive::HighFive $<BUILD_INTERFACE:h5lzf>
	PUBLIC hdf5::hdf5
)
target_include_directories(ndlar_hdf5_reader
	PUBLIC
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<INSTALL_INTERFACE:include>
	PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/src
)

# The command line converter.
add_executable(test_h5_reader
	test_h5_reader.cxx
	src/ndlar_reader_app.cpp
	src/geometry.cpp
)
target_link_libraries(test_h5_reader PRIVATE ndlar_hdf5_reader HighFive::HighFive HepEVD h5lzf)

if (ROOT_FOUND)
	target_sources(test_h5_reader PRIVATE src/to_root.cpp)
	target_compile_definitions(test_h5_reader PRIVATE ROOT_FOUND)
	target_link_libraries(test_h5_reader PRIVATE ${ROOT_LIBRARIES})
	# Dictionaries for the nested vector types in the output tree.
	target_include_directories(test_h5_reader PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
	root_generate_dictionary(G__ndlar_dict root_types.hpp LINKDEF src/root_linkdef.h MODULE test_h5_reader)
endif()

# Library Export Code...
include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

install(TARGETS ndlar_hdf5_reader
    EXPORT ndlar_hdf5_readerTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/ndlar
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/highfive/include/highfive
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT ndlar_hdf5_readerTargets
    FILE ndlar_hdf5_readerTargets.cmake
    NAMESPACE ndlar_hdf5_reader::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ndlar_hdf5_reader
)

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ndlar_hdf5_readerConfig.cmake"
    "include(CMakeFindDependencyMacro)\n"
    "find_dependency(HDF5 COMPONENTS C)\n"
    "include(\"\${CMAKE_CURRENT_LIST_DIR}/ndlar_hdf5_readerTargets.cmake\")\n"
)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/ndlar_hdf5_readerConfig.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ndlar_hdf5_reader
)
