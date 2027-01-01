vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO S-100ExpertTeam/OpenS100
    REF "${VERSION}"
    SHA512 247a8d1e8b3abc39a889c12ce011cec4b9da06fb315aaa0cee432fe1bad01a0ad19c95980323c0a2454a2f89b54d40e5e45d5718c70471879c61bb1bfe19e00e
    HEAD_REF main
)

vcpkg_check_features(OUT_FEATURE_OPTIONS FEATURE_OPTIONS
    FEATURES
        apps                OPENS100_BUILD_APPS
        coverage            OPENS100_BUILD_COVERAGE
        dataset             OPENS100_BUILD_DATASET
        feature-catalogue   OPENS100_BUILD_FEATURECATALOG
        geometry            OPENS100_BUILD_GEOMETRY
        lua-scripting       OPENS100_BUILD_LUASCRIPTING
        portrayal           OPENS100_BUILD_PORTRAYAL
        portrayal-catalogue OPENS100_BUILD_PORTRAYALCATALOGUE
        render-skia         OPENS100_BUILD_RENDER_SKIA
        route               OPENS100_BUILD_ROUTE
        ship                OPENS100_BUILD_SHIP
        system-database     OPENS100_BUILD_SYSTEMDATABASE
        view                OPENS100_BUILD_VIEW
)

vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        ${FEATURE_OPTIONS}
        -DOPENS100_BUILD_EXAMPLES=OFF
)
vcpkg_cmake_install()
vcpkg_cmake_config_fixup(CONFIG_PATH share/opens100)

if("apps" IN_LIST FEATURES)
    vcpkg_copy_tools(TOOL_NAMES opens100-render AUTO_CLEAN)
endif()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")

file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE.txt")
