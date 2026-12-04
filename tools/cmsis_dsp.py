"""Compile the same selected CMSIS kernels as cmake/cmsis-dsp.cmake."""
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DSP = ROOT / 'third_party/CMSIS-DSP'
SOURCES = [DSP / 'Source/FilteringFunctions/arm_fir_f32.c',
           DSP / 'Source/FastMathFunctions/arm_atan2_f32.c']


def flags(arm=True):
    result = ['-DDISABLEFLOAT16', '-I' + str(DSP / 'Include')]
    if arm:
        result += ['-I' + str(ROOT / 'third_party/cmsis_core/Include')]
    else:
        result += ['-D__GNUC_PYTHON__']  # CMSIS upstream HOST configuration.
    return result


def compile_objects(compiler, options, out, arm=True):
    objects = []
    for source in SOURCES:
        obj = out / (source.stem + '.o')
        subprocess.run([str(compiler), *options, *flags(arm), '-O3', '-funroll-loops',
                        '-I' + str(DSP / 'PrivateInclude'),
                        '-c', str(source), '-o', str(obj)], check=True)
        objects.append(str(obj))
    return objects
