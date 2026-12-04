include_guard(GLOBAL)

# Shared source library for M4 applications. Add kernels here when a consumer
# needs them; no runtime ABI, allocation or M0 linkage is introduced.
set(cmsis_dsp_root ${CMAKE_CURRENT_LIST_DIR}/../third_party/CMSIS-DSP)
add_library(cmsis_dsp_m4 STATIC
    ${cmsis_dsp_root}/Source/FilteringFunctions/arm_fir_f32.c
    ${cmsis_dsp_root}/Source/FastMathFunctions/arm_atan2_f32.c)
target_include_directories(cmsis_dsp_m4 SYSTEM PUBLIC
    ${cmsis_dsp_root}/Include
    ${CMAKE_CURRENT_LIST_DIR}/../third_party/cmsis_core/Include)
target_include_directories(cmsis_dsp_m4 PRIVATE ${cmsis_dsp_root}/PrivateInclude)
target_compile_definitions(cmsis_dsp_m4 PUBLIC DISABLEFLOAT16)
# Unroll the tap/copy loops for scalar streaming calls. CMSIS's optional
# ARM_MATH_LOOPUNROLL instead computes eight outputs together.
target_compile_options(cmsis_dsp_m4 PRIVATE ${m4_flags} -O3 -funroll-loops
    -ffunction-sections -fdata-sections -fno-unwind-tables
    -fno-asynchronous-unwind-tables)
# Preserve IEEE finite checks in consumers; do not propagate -ffast-math.
