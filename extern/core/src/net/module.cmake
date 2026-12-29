if(WIN32)
    target_link_libraries(pcc_net PRIVATE winhttp bcrypt)
endif()
