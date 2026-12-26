set(TARGET sd-train)

set(TRAIN_SOURCES
    ../common/log.cpp
    ../common/media_io.cpp
    preprocess.cpp
    main.cpp
)
if(WIN32 AND LUMINA_GUI_AVAILABLE)
    list(APPEND TRAIN_SOURCES gui.cpp)
endif()

add_executable(${TARGET} ${TRAIN_SOURCES})
lumina_add_app_icon(${TARGET})
set_target_properties(${TARGET} PROPERTIES OUTPUT_NAME Lumina-Artist-Train)
if(APPLE)
    sd_set_macos_rpaths(${TARGET})
endif()
target_include_directories(${TARGET} PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
    "${PROJECT_SOURCE_DIR}/src"
)
install(TARGETS ${TARGET} RUNTIME)
target_link_libraries(${TARGET} PRIVATE stable-diffusion zip ${CMAKE_THREAD_LIBS_INIT})
if(WIN32 AND LUMINA_GUI_AVAILABLE)
    target_compile_definitions(${TARGET} PRIVATE LUMINA_TRAIN_GUI)
    target_link_libraries(${TARGET} PRIVATE lumina_gui)
endif()
if(SD_WEBP)
    target_compile_definitions(${TARGET} PRIVATE SD_USE_WEBP)
    target_link_libraries(${TARGET} PRIVATE webp libwebpmux)
endif()
if(SD_WEBM)
    target_compile_definitions(${TARGET} PRIVATE SD_USE_WEBM)
    target_link_libraries(${TARGET} PRIVATE webm)
endif()
target_compile_features(${TARGET} PUBLIC c_std_11 cxx_std_17)
