cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nfc_provision_tests)
target_include_directories(app PRIVATE ../../src/nfc)
target_sources(app PRIVATE test.c ../../src/nfc/service.c ../../src/nfc/type2.c ../../src/nfc/spool_tag.c)

target_sources(app PRIVATE ../../src/nfc/weight_transaction.c)

target_include_directories(app PRIVATE ../../src)
target_compile_definitions(app PRIVATE CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER=1)
