set(TARGET sd-desktop)

if(NOT WIN32 OR NOT LUMINA_GUI_AVAILABLE)
    message(STATUS "Lumina-Artist desktop app currently targets Windows with Dear ImGui; skipping ${TARGET}")
    return()
endif()

add_executable(${TARGET}
    ../common/log.cpp
    ../common/media_io.cpp
    main.cpp
)
lumina_add_app_icon(${TARGET})
# Console subsystem so that the argument-driven CLI mode can write to the
# inherited stdout/pipe. The console window is hidden when the GUI starts.
set_target_properties(${TARGET} PROPERTIES OUTPUT_NAME Lumina-Artist-GUI WIN32_EXECUTABLE FALSE)
target_include_directories(${TARGET} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/src"
)
target_link_libraries(${TARGET} PRIVATE
    lumina_gui
    stable-diffusion zip ${CMAKE_THREAD_LIBS_INIT}
)
if(SD_WEBP)
    target_compile_definitions(${TARGET} PRIVATE SD_USE_WEBP)
    target_link_libraries(${TARGET} PRIVATE webp libwebpmux)
endif()
target_compile_features(${TARGET} PUBLIC c_std_11 cxx_std_17)
