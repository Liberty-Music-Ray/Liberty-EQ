# Liberty EQ. The sound engine (source/dsp) uses only the C++ standard library.
# The window (source/ui) is drawn with Direct2D and DirectWrite and is Windows-only.

smtg_add_vst3plugin(LibertyEQ
    source/entry.cpp
    source/processor.cpp
    source/processor.h
    source/controller.cpp
    source/controller.h
    source/presets.cpp
    source/presets.h
    source/shared_state.h
    source/ids.h
    source/eq_params.h
    source/dsp/engine.cpp
    source/ui/ui_core.cpp
    source/ui/ui_core.h
    source/ui/canvas.h
)

target_compile_features(LibertyEQ PUBLIC cxx_std_17)
target_include_directories(LibertyEQ PRIVATE source)
target_link_libraries(LibertyEQ PRIVATE sdk liberty_shared)

if(WIN32)
    target_sources(LibertyEQ PRIVATE
        source/ui/ui_win.cpp
        source/ui/ui_win.h
        source/ui/canvas_d2d.cpp
        source/ui/canvas_d2d.h)
    target_compile_definitions(LibertyEQ PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(LibertyEQ PRIVATE d2d1 dwrite user32 gdi32 shell32 ole32)
endif()
