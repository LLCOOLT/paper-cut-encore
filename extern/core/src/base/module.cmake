target_link_libraries(pcc_base PUBLIC Threads::Threads)
if(WIN32)
    target_link_libraries(pcc_base PUBLIC ws2_32)
endif()
