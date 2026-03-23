cmake_minimum_required(VERSION 3.20)

project(gw_gnd
    VERSION 1.0.0
    DESCRIPTION "Gateway Ground project."
)

enable_language(
    C
    CXX
    ASM
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
# === Build metadata ===
string(TIMESTAMP BUILD_UNIX_TIMESTAMP "%s" UTC)

execute_process(
    COMMAND git rev-parse --short=8 HEAD
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

execute_process(
    COMMAND git describe --tags --abbrev=0
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_TAG
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT GIT_TAG)
    set(GIT_TAG "v0.0.0")
endif()


# MAVLink (direktno setovane vrednosti)
set(MAVLINK_VERSION 2.0)
set(MAVLINK_DIALECT "common")


set(LSM_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE FILEPATH "Project source directory" FORCE)
set(LSM_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}" CACHE FILEPATH "Project binary directory" FORCE)

if (EXISTS ${LSM_SOURCE_DIR}/.venv)
    set(PYTHON_VENV_PATH "${LSM_SOURCE_DIR}/.venv")
elseif (EXISTS ${LSM_SOURCE_DIR}/venv)
    set(PYTHON_VENV_PATH "${LSM_SOURCE_DIR}/venv")
elseif (EXISTS ${LSM_SOURCE_DIR}/python_venv)
    set(PYTHON_VENV_PATH "${LSM_SOURCE_DIR}/python_venv")
else ()
    message(FATAL_ERROR "Python Virtual Environment not found!")
endif ()

if (CMAKE_HOST_WIN32)
    string(APPEND PYTHON_VENV_PATH "/Scripts")
elseif (CMAKE_HOST_UNIX)
    string(APPEND PYTHON_VENV_PATH "/bin")
endif ()

string(APPEND PYTHON_VENV_PATH "/python")

set(PYTHON_EXECUTABLE ${PYTHON_VENV_PATH} CACHE FILEPATH "Project python executable" FORCE)

# Messages Directory
if (EXISTS ${LSM_SOURCE_DIR}/messages)
    set(LSM_MESSAGES_DIR "${LSM_SOURCE_DIR}/messages" CACHE FILEPATH "Messages directory" FORCE)
else ()
    message(FATAL_ERROR "Messages folder not found!")
endif ()

set(DEVICE lpc1768)

# ==============================================================================
#	Add Common Flags
# ==============================================================================

# =============================================================
#	MCU flags
# =============================================================
set(MCU_FLAGS
    -mcpu=cortex-m3
    -mthumb
)

# =============================================================
# Config Extra options
# (https://gcc.gnu.org/onlinedocs/gcc/Code-Gen-Options.html)
# (https://gcc.gnu.org/onlinedocs/gcc-2.95.2/gcc_2.html#SEC10)
# =============================================================
set(EXTRA_OPTIONS
	-fdata-sections			# Place each function or data item into its own
							# section in the output file if the target supports
							# arbitrary sections.

	-ffunction-sections		# Place each function or data item into its own
							# section in the output file if the target supports
							# arbitrary sections.

	-fno-common				# Allocate even uninitialized global variables in
							# the bss section of the object file, rather than
							# generating them as common blocks.

	-fno-tree-loop-if-convert	#

	-fno-merge-constants	# do not attempt to merge identical constants
							# (string constants and floating-point constants)
							# across compilation units.

	-fshort-enums			# Allocate to an enum type only as many bytes as it
							# needs for the declared range of possible values.

	-fno-math-errno			# Do not set ERRNO after calling math functions that
							# are executed with a single instruction, e.g., 
                            # sqrt. A program that relies on IEEE exceptions for
                            # math error handling may want to use this flag for
                            # speed while maintaining IEEE arithmetic
                            # compatibility.
)

# =============================================================
#	Config debug info
# =============================================================
set(DEBUG_INFO
    -g3
    -gdwarf-2
)

# =============================================================
# Config dependancy
# =============================================================
set(DEPENDENCY_INFO
    -MMD
    -MP
    -MF "$(@:%.0=%.d)"
)

# =============================================================
#	Configure optimization levels
# =============================================================
set(OPT
    $<$<CONFIG:Debug>:-Og>
    $<$<CONFIG:Release>:-O3>
)

# =============================================================
#	Add compile options
# =============================================================
add_compile_options(
    ${MCU_FLAGS}
    ${EXTRA_OPTIONS}
    ${DEBUG_INFO}
    ${DEPENDENCY_INFO}
    ${OPT}
)

# ==============================================================================
#	Device configuration
# ==============================================================================
if (EXISTS ${LSM_SOURCE_DIR}/config)
    include_directories(config)
endif ()

if(EXISTS ${LSM_SOURCE_DIR}/config/dev_config.h)
    add_compile_definitions(DEV_CONFIG)
endif()

if(EXISTS ${LSM_SOURCE_DIR}/config/mav_config.h)
    add_compile_definitions(MAV_CONFIG)
endif()

# ==============================================================================
#	Add Subdirectories
# ==============================================================================

# =============================================================
#	devices
# =============================================================
add_subdirectory(devices/${DEVICE} ${LSM_BINARY_DIR}/devices/${DEVICE})

# =============================================================
#	drivers
# =============================================================
add_subdirectory(src/drivers/bootloader ${LSM_BINARY_DIR}/src/drivers/bootloader)

# =============================================================
#	middleware
# =============================================================
set(FREERTOS_CONFIG_FILE_DIRECTORY ${LSM_SOURCE_DIR}/config CACHE STRING "Absolute path to the directory with FreeRTOSConfig.h")
set(FREERTOS_HEAP "4" CACHE STRING "FreeRTOS heap model number. 1 .. 5. Or absolute path to custom heap source file")
set(FREERTOS_PORT "GCC_ARM_CM3" CACHE STRING "FreeRTOS port name")



# ==============================================================================
#	Add Subdirectories
# ==============================================================================
set(PROJECT_SOURCES
    devices/${DEVICE}/startup.S
    src/app/main.c
)

# Use root directory name as output name
get_filename_component(ROOT_DIR_NAME ${CMAKE_SOURCE_DIR} NAME)
set(EXECUTABLE ${ROOT_DIR_NAME}.elf)
add_executable(${EXECUTABLE} ${PROJECT_SOURCES})

target_include_directories(${EXECUTABLE}
PUBLIC
    src/app
    src/drivers/bootloader
)

target_compile_options(${DEVICE}
PRIVATE
	-w
)

# ==============================================================================
#	Add Linker Flags
# ==============================================================================
set(LINKER_FLAGS
    -specs=nosys.specs
    -lc
    -lm
    -lnosys
    -Wl,-Map=${ROOT_DIR_NAME}.map,--cref
    -Wl,--gc-sections
    -Wl,--print-memory-usage
)

target_link_options(${EXECUTABLE}
PRIVATE
    -T${LSM_SOURCE_DIR}/devices/${DEVICE}/linker.ld
    ${MCU_FLAGS}
    ${LINKER_FLAGS}
)

set(WARNING_OPTIONS
	-Wall					# Enable all warnings.

	-Wextra					# Enable extra warning flash which are not enabled
                            # by -Wall.

	-Wstack-usage=128		# Warn if the stack usage of a function might exceed
							# ceratin value.

	-Wshadow				# Warn whenever a local variable or type declaration
							# shadowsnother variable, parameter, type,
							# class member (in C++),
							# or instance variable (in Objective-C) or whenever
                            # a built-in function is shadowed.

	-Wconversion			# Warn for implicit conversions that may alter a
                            # value.

	-Wdouble-promotion		# Give a warning when a value of type float is
							# implicitly promoted to double.

    -Wno-unused-parameter	# surpress "unused" variable warnings
    -Wno-unused-function	# surpress "unused" function warnings
    -Wno-enum-conversion	# surpress enum conversion warning
)

target_compile_options(${EXECUTABLE}
PRIVATE
    ${WARNING_OPTIONS}
)

# ==============================================================================
#	Link Libraries
# ==============================================================================

target_link_libraries(${EXECUTABLE}
    # device
    ${DEVICE}

    # drivers
    bl
)

add_custom_command(TARGET ${EXECUTABLE}
	POST_BUILD
    COMMAND ${CMAKE_SIZE_UTIL} ${EXECUTABLE}
	COMMAND arm-none-eabi-objcopy -O ihex ${EXECUTABLE} ${ROOT_DIR_NAME}.hex
	COMMAND arm-none-eabi-objcopy -O binary ${EXECUTABLE} ${ROOT_DIR_NAME}.bin
)