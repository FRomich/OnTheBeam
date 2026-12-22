#TensorRT-11.5.0.63
#cuda_13.5.0_windows_x86_64.exe

## RoMa

ONNX для режимов `turbo` / `fast` / `base` / `precise` лежат в `engine/onnx` и распространяются вместе с программой.

Engine собирается на машине пользователя: **Build RoMa engine**, выбрать режим, **Build engine**. Готовые файлы пишутся в `engine/trt`. Если engine этого режима уже есть, повторная сборка не запускается.

В **RoMa** режим выбирается в Mode. Для работы нужен engine именно этой машины.
