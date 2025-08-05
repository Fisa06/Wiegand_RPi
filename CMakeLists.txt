cmake_minimum_required(VERSION 3.25.1)
project(Wiegand_RPi C)

set(CMAKE_C_STANDARD 11)

add_executable(Wiegand_RPi main.c)

# Custom output paths for Debug and Release
set_target_properties(Wiegand_RPi PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "/home/pi/Wiegand_RPi_build/release"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG   "/home/pi/Wiegand_RPi_build/debug"
)

# Link libraries
target_link_libraries(Wiegand_RPi pigpio pthread rt pigpiod_if2)
