# Layer the connected profile before the shared application defaults.
set(app_dir "${CMAKE_CURRENT_LIST_DIR}")
set(DRYSPOOL_TRANSPORT "coap" CACHE STRING "DrySpool cloud transport: coap or mqtt")
if(NOT DRYSPOOL_TRANSPORT MATCHES "^(coap|mqtt)$")
  message(FATAL_ERROR "DRYSPOOL_TRANSPORT must be coap or mqtt")
endif()
set(connected_conf
    "${app_dir}/config/network.conf"
    "${app_dir}/boards/nrf7002dk_nrf5340_cpuapp_ns.conf"
    "${app_dir}/config/${DRYSPOOL_TRANSPORT}.conf"
    "${app_dir}/config/fota.conf"
    "${app_dir}/prj.conf")
if(DRYSPOOL_TRANSPORT STREQUAL "mqtt")
  list(APPEND connected_conf "${app_dir}/config/memfault.conf")
endif()
set(${DEFAULT_IMAGE}_CONF_FILE "${connected_conf}"
    CACHE STRING "DrySpool connected application configuration")
