include(rfal_sources.cmake)
target_include_directories(app PRIVATE ${rfal_includes})
target_compile_definitions(app PRIVATE ST25R200)
target_sources(app PRIVATE ${rfal_sources} ntag215.c tag_memory.c type2.c spool_tag.c
  zephyr_port.c service.c shell.c weight_transaction.c)
target_sources_ifdef(CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER app PRIVATE
  scale_trigger.c scale_adapter.c weight_baseline.c weight_baseline_store.c)
