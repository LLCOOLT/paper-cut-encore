target_link_libraries(pcc_online PRIVATE pcc_base)
if(WIN32)
    target_link_libraries(pcc_online PRIVATE winhttp)
endif()
