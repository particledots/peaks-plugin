add_library(upk_engine STATIC
    src/DrumEngine.cpp
    src/fw/bass_drum.cpp
    src/fw/snare_drum.cpp
    src/fw/high_hat.cpp
    src/fw/fm_drum.cpp
    src/fw/resources.cpp
)
target_include_directories(upk_engine PUBLIC include)

if(UPK_BUILD_TESTS)
    add_executable(upk_engine_test tests/engine_test.cpp)
    target_link_libraries(upk_engine_test PRIVATE upk_engine)
    add_test(NAME engine COMMAND upk_engine_test)
endif()
