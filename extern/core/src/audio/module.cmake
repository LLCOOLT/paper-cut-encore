# libopus is the including program's, not core's. Either it has a target `opus` before it adds core, with opus.h's
# folder in its interface; or PCC_OPUS_FOLDER names a decoder-only copy of libopus's source, which is then built here
# (core's own tests). With neither, the Opus part is left out.
set(PCC_OPUS_FOLDER "" CACHE PATH "Folder of libopus's source: include, celt, silk and src")

if(NOT TARGET opus AND PCC_OPUS_FOLDER)
    file(GLOB_RECURSE opus_sources CONFIGURE_DEPENDS
        ${PCC_OPUS_FOLDER}/celt/*.c ${PCC_OPUS_FOLDER}/silk/*.c ${PCC_OPUS_FOLDER}/src/*.c)
    add_library(opus STATIC ${opus_sources})
    target_compile_definitions(opus PRIVATE OPUS_BUILD VAR_ARRAYS HAVE_LRINT HAVE_LRINTF)
    target_compile_options(opus PRIVATE -O2 -w)
    target_include_directories(opus PUBLIC ${PCC_OPUS_FOLDER}/include PRIVATE ${PCC_OPUS_FOLDER}/celt
        ${PCC_OPUS_FOLDER}/silk ${PCC_OPUS_FOLDER}/silk/float ${PCC_OPUS_FOLDER}/src)
endif()

if(TARGET opus)
    target_link_libraries(pcc_audio PRIVATE opus)
else()
    message(WARNING "pcc_audio: no libopus, so its Opus part and that test are left out (PCC_OPUS_FOLDER)")
    get_target_property(audio_sources pcc_audio SOURCES)
    list(FILTER audio_sources EXCLUDE REGEX "opus[a-z_]*\\.cpp$")
    set_target_properties(pcc_audio PROPERTIES SOURCES "${audio_sources}")
    target_compile_definitions(pcc_audio PUBLIC PCC_AUDIO_NO_OPUS)
    if(PCC_TESTS)
        cmake_language(DEFER CALL set_tests_properties audio_opus PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
