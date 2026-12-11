add_library(upk_engine STATIC
    src/DrumEngine.cpp
    src/ModEngine.cpp
    src/CcStream.cpp
    src/fw/bass_drum.cpp
    src/fw/snare_drum.cpp
    src/fw/high_hat.cpp
    src/fw/fm_drum.cpp
    src/fw/multistage_envelope.cpp
    src/fw/lfo.cpp
    src/fw/pulse_shaper.cpp
    src/fw/pulse_randomizer.cpp
    src/fw/resources.cpp
)
target_include_directories(upk_engine PUBLIC include)

if(UPK_BUILD_TESTS)
    add_executable(upk_engine_test tests/engine_test.cpp)
    target_link_libraries(upk_engine_test PRIVATE upk_engine)
    add_test(NAME engine COMMAND upk_engine_test)
    add_executable(upk_mod_test tests/mod_test.cpp)
    target_link_libraries(upk_mod_test PRIVATE upk_engine)
    add_test(NAME modulation COMMAND upk_mod_test)
    add_executable(upk_ccdump tests/ccdump.cpp)
    target_link_libraries(upk_ccdump PRIVATE upk_engine)
    find_program(UPK_NODE NAMES node nodejs)
    if(UPK_NODE)
        add_test(NAME mapper COMMAND ${CMAKE_COMMAND} -E env UPK_CCDUMP=$<TARGET_FILE:upk_ccdump>
            ${UPK_NODE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js ${PROJECT_SOURCE_DIR}/tools/mapper/Peaks-Mapper.js
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Tetrad-Mapper.js ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Hillside-Mapper.js)
    endif()
endif()
