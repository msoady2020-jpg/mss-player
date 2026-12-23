# Packaging: a portable ZIP from CPack, and hooks for the Windows installer.
set(CPACK_PACKAGE_NAME "MSS Player")
set(CPACK_PACKAGE_VENDOR "MSS")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "MSS Player")
set(CPACK_PACKAGE_EXECUTABLES "mss-player" "MSS Player")
set(CPACK_STRIP_FILES FALSE)

if(WIN32 AND MSS_BUILD_APP)
    set(CPACK_GENERATOR "ZIP")
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    include(CPack)
endif()

# `cmake --build . --target mss-portable` produces dist/MSS-Player-<version>-portable.zip
if(WIN32 AND MSS_BUILD_APP)
    add_custom_target(mss-portable
        COMMAND ${CMAKE_COMMAND} -E echo "Portable build: run packaging/windows/package-portable.ps1"
        COMMENT "Use the packaging script so Qt and libmpv are collected next to the exe")
endif()
