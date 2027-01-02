# OpenS100 - CMake build of the library modules that are already platform-neutral.
#
# This is the "walking skeleton" of roadmap Phase 4/5 (Documents/TechDocs/
# 2026-11-09-cmake-vcpkg-skeleton.md): configure -> build -> install -> find_package(opens100)
# -> vcpkg port -> an external consumer. Modules join this build as they lose their Windows-only
# dependencies; until then the Visual Studio solution (OpenS100.sln) remains the full build and
# both build the same source files.
#
#   cmake -S . -B build/cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
#   cmake --build build/cmake
#   cmake --install build/cmake --prefix build/install
cmake_minimum_required(VERSION 3.24)

project(opens100
    VERSION 0.2.3
    DESCRIPTION "Core C++ library for IHO S-100 hydrographic data"
    HOMEPAGE_URL "https://github.com/S-100ExpertTeam/OpenS100"
    # C is here for the packages of the C libraries (HDF5, libxml2, OpenSSL): the checks they
    # make for Threads and Iconv then run as C, as those libraries were built.
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(OPENS100_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(OPENS100_BUILD_GEOMETRY "Build opens100::geometry (GeoMetryLibrary)" ON)
option(OPENS100_BUILD_FEATURECATALOG "Build opens100::featurecatalog (FeatureCatalog)" ON)
option(OPENS100_BUILD_PORTRAYALCATALOGUE "Build opens100::portrayalcatalogue (PortrayalCatalogue)" ON)
option(OPENS100_BUILD_SYSTEMDATABASE "Build opens100::sdb (SystemDatabase)" ON)

if(OPENS100_BUILD_PORTRAYALCATALOGUE AND NOT (OPENS100_BUILD_GEOMETRY AND OPENS100_BUILD_FEATURECATALOG))
    message(FATAL_ERROR "opens100::portrayalcatalogue needs opens100::geometry and opens100::featurecatalog")
endif()
option(OPENS100_BUILD_COVERAGE "Build opens100::coverage (Coverage)" ON)
option(OPENS100_BUILD_ROUTE "Build opens100::route (Route: the route plan model, its geometry and editing, S-421 and RTZ files)" ON)
option(OPENS100_BUILD_SHIP "Build opens100::ship (Ship: own ship and AIS targets, NMEA 0183 and AIS sentences, the scene of ships)" ON)
option(OPENS100_BUILD_DATASET "Build opens100::dataset (GISLibrary: dataset model and ISO 8211, GML, HDF5 readers)" ON)
option(OPENS100_BUILD_LUASCRIPTING "Build opens100::luascripting (LuaScriptingReference: the Lua session of S-100 Part 9a portrayal)" ON)

option(OPENS100_BUILD_PORTRAYAL "Build opens100::portrayal (GISLibrary: drawing instruction model and the portrayal run)" ON)

if(OPENS100_BUILD_PORTRAYAL AND NOT (OPENS100_BUILD_DATASET AND OPENS100_BUILD_LUASCRIPTING))
    message(FATAL_ERROR "opens100::portrayal needs opens100::dataset and opens100::luascripting")
endif()
option(OPENS100_BUILD_VIEW "Build opens100::view (GISLibrary: a view of layers - the layer manager, grids, exchange catalogues, the System Database chart)" ON)

if(OPENS100_BUILD_VIEW AND NOT (OPENS100_BUILD_PORTRAYAL AND OPENS100_BUILD_SYSTEMDATABASE AND OPENS100_BUILD_COVERAGE))
    message(FATAL_ERROR "opens100::view needs opens100::portrayal, opens100::sdb and opens100::coverage")
endif()
if(OPENS100_BUILD_VIEW AND NOT OPENS100_BUILD_ROUTE)
    message(FATAL_ERROR "opens100::view needs opens100::route")
endif()
if(OPENS100_BUILD_VIEW AND NOT OPENS100_BUILD_SHIP)
    message(FATAL_ERROR "opens100::view needs opens100::ship")
endif()
option(OPENS100_BUILD_RENDER_SKIA "Build opens100::render-skia (RenderSkia: the Skia backend of the renderer)" OFF)

if(OPENS100_BUILD_RENDER_SKIA AND NOT OPENS100_BUILD_PORTRAYAL)
    message(FATAL_ERROR "opens100::render-skia needs opens100::portrayal")
endif()
if(OPENS100_BUILD_LUASCRIPTING AND NOT OPENS100_BUILD_FEATURECATALOG)
    message(FATAL_ERROR "opens100::luascripting needs opens100::featurecatalog")
endif()
if(OPENS100_BUILD_DATASET AND NOT OPENS100_BUILD_PORTRAYALCATALOGUE)
    message(FATAL_ERROR "opens100::dataset needs opens100::portrayalcatalogue")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

find_package(GeographicLib CONFIG REQUIRED)
if(OPENS100_BUILD_COVERAGE OR OPENS100_BUILD_DATASET)
    find_package(hdf5 CONFIG REQUIRED)
    # HDF5 is shared or static with the vcpkg triplet; link whichever one the package provides.
    if(TARGET hdf5::hdf5-shared)
        set(OPENS100_HDF5_TARGET hdf5::hdf5-shared)
    else()
        set(OPENS100_HDF5_TARGET hdf5::hdf5-static)
    endif()
endif()
if(OPENS100_BUILD_DATASET)
    find_package(pugixml CONFIG REQUIRED)
    find_package(polyclipping CONFIG REQUIRED)
    find_package(Boost REQUIRED)   # Boost.Geometry, header-only
    find_package(OpenSSL REQUIRED) # Base64 of the certificates in an exchange catalogue
endif()
if(OPENS100_BUILD_LUASCRIPTING)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
    find_package(LuaJIT REQUIRED)
endif()
if(OPENS100_BUILD_PORTRAYAL)
    find_package(LibXml2 REQUIRED)
    find_package(LibXslt REQUIRED)   # XSLT 1.0 portrayal rules
endif()
if(OPENS100_BUILD_RENDER_SKIA)
    find_package(unofficial-skia CONFIG REQUIRED)
endif()
if(OPENS100_BUILD_FEATURECATALOG)
    find_package(pugixml CONFIG REQUIRED)
    find_package(utf8cpp CONFIG REQUIRED)
endif()
if(OPENS100_BUILD_ROUTE)
    find_package(pugixml CONFIG REQUIRED)
endif()
if(OPENS100_BUILD_SYSTEMDATABASE)
    find_package(unofficial-sqlite3 CONFIG REQUIRED)
    # S-100 Part 15 data protection (DataProtection, ZipArchive, ProtectedImport).
    find_package(pugixml CONFIG REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(ZLIB REQUIRED)
endif()

# Headers are installed as <prefix>/include/opens100/<Module>/<header>, the same relative layout
# as the source tree, so the modules' "../Other/x.h" includes keep working after installation and
# consumers write  #include <FeatureCatalog/FeatureCatalogue.h>.
set(OPENS100_INSTALL_INCLUDEDIR "${CMAKE_INSTALL_INCLUDEDIR}/opens100")

# opens100_add_module(<target> <directory> [DEPENDS <targets>...]
#                     [EXCLUDE <source names>...] | [SOURCES <source names>...])
# A static library from a source directory: every *.cpp in it (the .vcxproj lists exactly those)
# except the EXCLUDE names, or only the SOURCES names (both without ".cpp"). A directory shared
# by two targets has its headers installed by the one without SOURCES.
function(opens100_add_module target directory)
    cmake_parse_arguments(ARG "" "" "DEPENDS;EXCLUDE;SOURCES" ${ARGN})

    if(ARG_SOURCES)
        set(sources "")
        foreach(name IN LISTS ARG_SOURCES)
            if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/${name}.cpp")
                message(FATAL_ERROR "opens100_add_module(${target}): SOURCES names ${directory}/${name}.cpp, which does not exist")
            endif()
            list(APPEND sources "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/${name}.cpp")
        endforeach()
    else()
        file(GLOB sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/*.cpp")
    endif()
    foreach(name IN LISTS ARG_EXCLUDE)
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/${name}.cpp")
            message(FATAL_ERROR "opens100_add_module(${target}): EXCLUDE names ${directory}/${name}.cpp, which does not exist")
        endif()
        list(REMOVE_ITEM sources "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/${name}.cpp")
    endforeach()
    file(GLOB headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${directory}/*.h")
    list(FILTER headers EXCLUDE REGEX "/(stdafx|targetver|resource)\\.h$")

    add_library(${target} STATIC ${sources})
    add_library(opens100::${target} ALIAS ${target})
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "opens100_${target}"
        DEBUG_POSTFIX "d")

    target_include_directories(${target}
        PUBLIC
            "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
            "$<INSTALL_INTERFACE:${OPENS100_INSTALL_INCLUDEDIR}>"
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/${directory}")
    target_link_libraries(${target} PUBLIC ${ARG_DEPENDS})

    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive-)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
        if(OPENS100_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
        if(OPENS100_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()

    install(TARGETS ${target} EXPORT opens100Targets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    if(NOT ARG_SOURCES)
        install(FILES ${headers} DESTINATION "${OPENS100_INSTALL_INCLUDEDIR}/${directory}")
    endif()
endfunction()

# Dependency order: latlon <- geometry, featurecatalog <- portrayalcatalogue; sdb stands alone.
# The portrayal catalogue here is the catalogue data. Its symbol, line style, area fill and colour
# profile files are listed in a Portrayal::ResourceStore the application supplies; the render code
# reads their pictures when it first draws them.
opens100_add_module(latlon LatLonUtility DEPENDS GeographicLib::GeographicLib)
if(OPENS100_BUILD_GEOMETRY)
    opens100_add_module(geometry GeoMetryLibrary DEPENDS latlon)
endif()
if(OPENS100_BUILD_FEATURECATALOG)
    opens100_add_module(featurecatalog FeatureCatalog DEPENDS latlon pugixml::pugixml utf8cpp::utf8cpp)
endif()
if(OPENS100_BUILD_PORTRAYALCATALOGUE)
    opens100_add_module(portrayalcatalogue PortrayalCatalogue DEPENDS latlon geometry featurecatalog pugixml::pugixml)
endif()
if(OPENS100_BUILD_SYSTEMDATABASE)
    opens100_add_module(sdb SystemDatabase DEPENDS unofficial::sqlite3::sqlite3 pugixml::pugixml OpenSSL::Crypto ZLIB::ZLIB)
endif()

if(OPENS100_BUILD_ROUTE)
    # A planned route: the model with the S-421 (IEC 63173-1) attributes, its editing, the turn
    # arcs and the cross-track corridor, what is drawn of it and what the pointer means on it,
    # and S-421 and RTZ files (Documents/TechDocs/2026-11-27-route-backport-plan.md). It knows
    # no renderer and no dataset.
    opens100_add_module(route Route DEPENDS latlon pugixml::pugixml)
endif()

if(OPENS100_BUILD_SHIP)
    # Own ship and the AIS targets about it: what is known of them, NMEA 0183 and AIS
    # sentences read into that, closest approach, and the scene a view draws of them. It
    # knows no dataset, no renderer and no port; a view draws its scene (GISLibrary/ShipLayer).
    opens100_add_module(ship Ship DEPENDS latlon)
endif()

if(OPENS100_BUILD_COVERAGE)
    # S-100 Part 10c gridded coverages: grid model, HDF5 reader, lookups (Documents/TechDocs/2026-11-11-coverage-backport-plan.md).
    opens100_add_module(coverage Coverage DEPENDS ${OPENS100_HDF5_TARGET})
    if(TARGET hdf5::hdf5-shared)
        target_compile_definitions(coverage PUBLIC H5_BUILT_AS_DYNAMIC_LIB)
    endif()
endif()

if(OPENS100_BUILD_DATASET)
    # The dataset model and its readers: S-101 ISO 8211 cells (S101Cell), GML datasets (S10XGML)
    # and HDF5 datasets (S100H5). GISLibrary without its display, portrayal-run and System
    # Database parts; the list of what is left out is in cmake/GISLibraryDatasetSources.cmake.
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/GISLibraryDatasetSources.cmake")
    opens100_add_module(dataset GISLibrary
        DEPENDS latlon geometry featurecatalog portrayalcatalogue
                pugixml::pugixml polyclipping::polyclipping Boost::headers OpenSSL::Crypto
                ${OPENS100_HDF5_TARGET}
        EXCLUDE ${OPENS100_GISLIBRARY_NON_DATASET_SOURCES})
    target_compile_definitions(dataset
        # spatial_association (a plain struct of the Lua scripting module) is named by the feature
        # model; without this it would be declared __declspec(dllimport) on Windows.
        PUBLIC KRS_LUA_SCRIPT_REFERENCE_STATIC)
    if(TARGET hdf5::hdf5-shared)
        target_compile_definitions(dataset PUBLIC H5_BUILT_AS_DYNAMIC_LIB)
    endif()
    if(MSVC)
        # The same conversion warnings GISLibrary.vcxproj disables for these legacy sources.
        target_compile_options(dataset PRIVATE /wd4244 /wd4267 /wd4245 /wd4389 /wd4251)
    else()
        target_compile_options(dataset PRIVATE -Wno-sign-compare -Wno-unused-parameter)
    endif()
    if(NOT OPENS100_BUILD_LUASCRIPTING)
        install(FILES
            LuaScriptingReference/LuaScriptingReference.h
            LuaScriptingReference/spatial_association.h
            DESTINATION "${OPENS100_INSTALL_INCLUDEDIR}/LuaScriptingReference")
    endif()
endif()

if(OPENS100_BUILD_LUASCRIPTING)
    # The Lua side of S-100 Part 9a portrayal: a Lua session, the standard host-call table and the
    # drawing instruction results. S-100 requires Lua 5.1; LuaJIT implements it. The host
    # functions that answer the rules from a dataset are still in the Visual Studio solution.
    # lua_helpers.cpp is in no project (it includes a header that does not exist).
    opens100_add_module(luascripting LuaScriptingReference
        DEPENDS featurecatalog LuaJIT::LuaJIT
        EXCLUDE lua_helpers)
    target_compile_definitions(luascripting PUBLIC KRS_LUA_SCRIPT_REFERENCE_STATIC)
    if(MSVC)
        # LuaScriptingReference.vcxproj builds at /W3; these are the /W4 warnings its sources raise.
        target_compile_options(luascripting PRIVATE /wd4100 /wd4244 /wd4456 /wd4505 /wd4706)
    else()
        target_compile_options(luascripting PRIVATE -Wno-unused-parameter -Wno-unused-function -Wno-shadow)
    endif()
endif()

if(OPENS100_BUILD_PORTRAYAL)
    # What is to be drawn: the portrayal rules of a product run over a dataset and leave drawing
    # instructions (S-100 Part 9) in the dataset's PCOutputSchemaManager. Nothing here draws; a
    # renderer visits the instructions (SENC_InstructionVisitor). The sources are the part of
    # GISLibrary listed in cmake/GISLibraryDatasetSources.cmake.
    opens100_add_module(portrayal GISLibrary
        DEPENDS dataset luascripting LibXslt::LibXslt LibXml2::LibXml2
        SOURCES ${OPENS100_GISLIBRARY_PORTRAYAL_SOURCES})
    if(MSVC)
        # As for dataset.
        target_compile_options(portrayal PRIVATE /wd4244 /wd4267 /wd4245 /wd4389 /wd4251)
    else()
        target_compile_options(portrayal PRIVATE -Wno-sign-compare -Wno-unused-parameter)
    endif()
endif()

if(OPENS100_BUILD_RENDER_SKIA)
    # A backend of the renderer: IRenderer on a Skia canvas, and a picture in memory with its PNG
    # file for drawing with no window (Documents/TechDocs/2026-11-19-r6-skia-backend-design.md).
    # Skia is public: the canvas is the application's.
    opens100_add_module(render-skia RenderSkia DEPENDS portrayal unofficial::skia::skia)
endif()

if(OPENS100_BUILD_VIEW)
    # A view of layers: what is open, in what order it is drawn, and the layers that draw
    # themselves. It draws on a ViewFrame; the frame of a backend is another target.
    opens100_add_module(view GISLibrary
        DEPENDS portrayal sdb coverage route ship
        SOURCES ${OPENS100_GISLIBRARY_VIEW_SOURCES})
    if(MSVC)
        target_compile_options(view PRIVATE /wd4244 /wd4267 /wd4245 /wd4389 /wd4251)
    else()
        target_compile_options(view PRIVATE -Wno-sign-compare -Wno-unused-parameter)
    endif()
endif()

if(OPENS100_BUILD_VIEW AND OPENS100_BUILD_RENDER_SKIA)
    # The frame of a view on Skia: a view drawn with no window, as a PNG file; on Windows also
    # onto a device context.
    opens100_add_module(view-skia GISLibrary
        DEPENDS view render-skia
        SOURCES ${OPENS100_GISLIBRARY_VIEW_SKIA_SOURCES})
    if(MSVC)
        target_compile_options(view-skia PRIVATE /wd4244 /wd4267 /wd4245 /wd4389 /wd4251)
    else()
        target_compile_options(view-skia PRIVATE -Wno-sign-compare -Wno-unused-parameter)
    endif()
endif()

option(OPENS100_BUILD_C_API "Build opens100::c (CApi: the C API over a view and its Skia frame)" OFF)
if(OPENS100_BUILD_C_API)
    if(NOT TARGET view-skia)
        message(FATAL_ERROR "opens100::c needs opens100::view-skia (OPENS100_BUILD_VIEW and OPENS100_BUILD_RENDER_SKIA)")
    endif()
    # What C, and every language that calls C, sees of the library: one header, no C++ type.
    opens100_add_module(c CApi DEPENDS view-skia)
    target_compile_definitions(c PRIVATE OPENS100_VERSION="${PROJECT_VERSION}")

    # The same API as one shared library (opens100.dll, libopens100.so) with the modules inside
    # it: what a language without a C++ linker loads (C#, Swift, Kotlin, Python). Where position
    # independent code is not the default, the modules need CMAKE_POSITION_INDEPENDENT_CODE=ON.
    option(OPENS100_BUILD_C_API_SHARED "Build opens100::c-shared (the C API as a shared library)" OFF)
    if(OPENS100_BUILD_C_API_SHARED)
        file(GLOB c_api_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/CApi/*.cpp")
        add_library(c-shared SHARED ${c_api_sources})
        add_library(opens100::c-shared ALIAS c-shared)
        set_target_properties(c-shared PROPERTIES
            OUTPUT_NAME "opens100"
            CXX_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON
            VERSION ${PROJECT_VERSION}
            SOVERSION 0)
        target_include_directories(c-shared PUBLIC
            "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
            "$<INSTALL_INTERFACE:${OPENS100_INSTALL_INCLUDEDIR}>")
        target_compile_definitions(c-shared
            PUBLIC OPENS100_C_SHARED
            PRIVATE OPENS100_C_BUILDING OPENS100_VERSION="${PROJECT_VERSION}")
        target_link_libraries(c-shared PRIVATE view-skia)
        if(MSVC)
            target_compile_options(c-shared PRIVATE /utf-8 /W4 /permissive-)
            target_compile_definitions(c-shared PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
        else()
            target_compile_options(c-shared PRIVATE -Wall -Wextra)
        endif()
        install(TARGETS c-shared EXPORT opens100Targets
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    endif()
endif()

# The tests of the C API (Tests/CApiTests): Python, which loads the shared library as another
# language does. Run them with ctest.
option(OPENS100_BUILD_C_API_TESTS "Add the tests of the C API (needs OPENS100_BUILD_C_API_SHARED and Python 3.10)" OFF)
if(OPENS100_BUILD_C_API_TESTS)
    if(NOT TARGET c-shared)
        message(FATAL_ERROR "The tests of the C API need opens100::c-shared (OPENS100_BUILD_C_API and OPENS100_BUILD_C_API_SHARED)")
    endif()
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    enable_testing()
    foreach(name IN ITEMS api view content settings over edit grids database report)
        add_test(NAME c_api_${name}
            COMMAND "${Python3_EXECUTABLE}" -B -m unittest -v test_${name}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CApiTests")
        set_tests_properties(c_api_${name} PROPERTIES
            ENVIRONMENT "OPENS100_LIBRARY=$<TARGET_FILE:c-shared>;PYTHONUTF8=1"
            TIMEOUT 300)
    endforeach()
endif()

option(OPENS100_BUILD_EXAMPLES "Build the examples that are part of this build (examples/view, examples/c)" OFF)
if(OPENS100_BUILD_EXAMPLES AND TARGET c)
    # The C API called from C. The libraries behind it are C++, so the C++ linker links it.
    add_executable(opens100_c_view examples/c/main.c)
    target_link_libraries(opens100_c_view PRIVATE c)
    set_target_properties(opens100_c_view PROPERTIES LINKER_LANGUAGE CXX)
    if(MSVC)
        target_compile_options(opens100_c_view PRIVATE /utf-8 /W4)
    else()
        target_compile_options(opens100_c_view PRIVATE -Wall -Wextra)
    endif()
endif()
if(OPENS100_BUILD_EXAMPLES AND TARGET view-skia)
    # A view of several layers drawn with no window, as a PNG file.
    add_executable(opens100_view examples/view/main.cpp)
    target_link_libraries(opens100_view PRIVATE view-skia)
    if(MSVC)
        target_compile_options(opens100_view PRIVATE /utf-8 /W4)
    endif()
endif()

option(OPENS100_BUILD_APPS "Build the command line programs (apps/): opens100-render" OFF)
if(OPENS100_BUILD_APPS)
    if(NOT TARGET view-skia)
        message(FATAL_ERROR "The programs of apps/ need opens100::view-skia (OPENS100_BUILD_VIEW and OPENS100_BUILD_RENDER_SKIA)")
    endif()
    find_package(nlohmann_json CONFIG REQUIRED)
    # Draws datasets as a PNG file from a job file (apps/render/README.md).
    add_executable(opens100-render apps/render/main.cpp)
    target_link_libraries(opens100-render PRIVATE view-skia nlohmann_json::nlohmann_json)
    if(MSVC)
        target_compile_options(opens100-render PRIVATE /utf-8 /W4)
    endif()
    install(TARGETS opens100-render RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

# --- package ------------------------------------------------------------------------------
set(OPENS100_INSTALL_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/opens100")

install(EXPORT opens100Targets
    NAMESPACE opens100::
    DESTINATION "${OPENS100_INSTALL_CMAKEDIR}")

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/opens100Config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/opens100Config.cmake"
    INSTALL_DESTINATION "${OPENS100_INSTALL_CMAKEDIR}")
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/opens100ConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion)   # 0.x: every minor may break the API

if(OPENS100_BUILD_LUASCRIPTING)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindLuaJIT.cmake" DESTINATION "${OPENS100_INSTALL_CMAKEDIR}")
endif()
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/opens100Config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/opens100ConfigVersion.cmake"
    DESTINATION "${OPENS100_INSTALL_CMAKEDIR}")
