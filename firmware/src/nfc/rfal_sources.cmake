set(rfal_root "${CMAKE_CURRENT_LIST_DIR}/../../vendor/st25rx00/rfal")
set(rfal_includes "${CMAKE_CURRENT_LIST_DIR}" "${rfal_root}/include"
    "${rfal_root}/source" "${rfal_root}/source/st25r200")
set(rfal_sources
    "${rfal_root}/source/rfal_analogConfig.c"
    "${rfal_root}/source/rfal_crc.c"
    "${rfal_root}/source/rfal_nfca.c"
    "${rfal_root}/source/rfal_t2t.c"
    "${rfal_root}/source/st25r200/rfal_rfst25r200.c"
    "${rfal_root}/source/st25r200/st25r200.c"
    "${rfal_root}/source/st25r200/st25r200_com.c"
    "${CMAKE_CURRENT_LIST_DIR}/st25r200_irq_poll.c")
