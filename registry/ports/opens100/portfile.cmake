vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH SOURCE_PATH
    REPO S-100ExpertTeam/OpenS100
    REF "${VERSION}"
    SHA512 aa03cede3f97bfeb4b3f67f0d4125dd01f6d347f219c0f86b90787d585d80616d3191ec53869b9fa7cac7cb71a4dff100a3d969be536e14612fcf5b766c8ede6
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
