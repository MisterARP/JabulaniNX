# Empaquetado del NRO con las funciones de devkitPro (Switch.cmake).
# Requiere: devkitA64, libnx y switch-tools (dkp-pacman -S switch-dev).

function(jnx_make_nro target)
    target_link_libraries(${target} PRIVATE nx)

    nx_generate_nacp(${target}.nacp
        NAME    "JabulaniNX"
        AUTHOR  "JabulaniNX contributors"
        VERSION "${PROJECT_VERSION}"
    )

    set(_icon "${CMAKE_SOURCE_DIR}/dist/switch/icon.jpg")
    if(EXISTS "${_icon}")
        nx_create_nro(${target} NACP ${target}.nacp ICON "${_icon}")
    else()
        nx_create_nro(${target} NACP ${target}.nacp)
    endif()
endfunction()
