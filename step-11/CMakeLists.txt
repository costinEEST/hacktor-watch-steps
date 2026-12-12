cmake_minimum_required(VERSION 3.20.0)

# The Hacktor Watch has no board definition in Zephyr yet. We build for the
# closest upstream board and describe the watch hardware in app.overlay.
set(BOARD esp32s3_devkitc/esp32s3/procpu CACHE STRING "Default Zephyr board")

# Personal settings (your name, Wi-Fi, watch id) live in local.conf, which git
# ignores. Copy local.conf.example to local.conf and edit it.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/local.conf)
  list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/local.conf)
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(hacktor_workshop)

# Every .c file that is part of the firmware is listed here.
target_sources(app PRIVATE
    src/main.c
    src/display.c
    src/watchface.c
    src/clock.c
    src/battery.c
    src/imu.c
    src/assets/step_icon.c
    src/power.c
    src/haptic.c
    src/chime.c # bonus (step 9): a vibration on every full hour
    src/net.c
    src/notify.c
    src/quiz.c
)

# clock.c reads the time of the build from __DATE__ and __TIME__. Recompile it
# on every build, or the watch would start at the time clock.c last changed.
add_custom_target(build_time COMMAND ${CMAKE_COMMAND} -E touch_nocreate
                  ${CMAKE_CURRENT_SOURCE_DIR}/src/clock.c)
add_dependencies(app build_time)

# Optional: the "shot" shell command, for screenshots (see tools/screenshot.py).
target_sources_ifdef(CONFIG_HACKTOR_SCREENSHOT app PRIVATE src/screenshot.c)
