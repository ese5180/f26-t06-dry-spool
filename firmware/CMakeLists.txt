cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(dryspool)

target_include_directories(app PRIVATE src)
target_sources(app PRIVATE
  src/main.c
  src/sensors/bme280.c
  src/sensors/nau7802.c
  src/control/fan.c
  src/control/fan_worker.c
  src/spool/profile.c
  src/spool/calibration.c
  src/shell/commands.c
  src/readings.c
)

if(CONFIG_DRYSPOOL_CLOUD)
  include(cmake/memfault.cmake)
  target_sources(app PRIVATE src/cloud/telemetry.c src/cloud/box_shadow.c src/cloud/transport.c)
  if(CONFIG_DRYSPOOL_MQTT_PUSH)
    target_sources(app PRIVATE src/cloud/mqtt_worker.c)
  else()
    target_sources(app PRIVATE src/cloud/cloud.c)
  endif()
  target_sources_ifdef(CONFIG_SAMPLE_MEMFAULT_FOTA app PRIVATE src/ota/trial_image.c)
  if("${CONFIG_MEMFAULT_NCS_PROJECT_KEY}" STREQUAL "")
    message(WARNING "No Memfault project key configured. For release checks, build with -DEXTRA_CONF_FILE=<absolute path to firmware/local.conf>.")
  endif()
endif()

if(CONFIG_DRYSPOOL_NFC)
  add_subdirectory(src/nfc)
endif()
if(CONFIG_DRYSPOOL_CLOUD AND CONFIG_DRYSPOOL_NFC)
  target_sources(app PRIVATE src/cloud/nfc_shadow.c)
endif()
