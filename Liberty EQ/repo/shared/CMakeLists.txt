# Small shared header (colours and limits) used by Liberty EQ.
#
# Design rule: anything in shared/dsp stays independent of any plugin framework
# (plain C++ only, no VST3 SDK headers). That keeps the audio math reusable and
# unit-testable. VST3-specific code lives in each plugin's own folder.

add_library(liberty_shared STATIC
    src/LibertyShared.cpp
)

target_include_directories(liberty_shared PUBLIC include)
target_compile_features(liberty_shared PUBLIC cxx_std_17)
