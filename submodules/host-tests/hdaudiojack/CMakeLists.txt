# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-3.0-or-later (https://spdx.org/licenses/GPL-3.0-or-later)
# PURPOSE:     HDAudio driver jack verbs and answers (drivers/wdm/audio/drivers/hdaudio/hdaudiojack.h, the code the driver compiles), under ASan and UBSan
# COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>

add_executable(hdaudiojack t_jack.c)
target_include_directories(hdaudiojack PRIVATE ${REACTOS_HOST_SOURCE_ROOT}/drivers/wdm/audio/drivers/hdaudio)
target_compile_options(hdaudiojack PRIVATE -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all)
target_link_options(hdaudiojack PRIVATE -fsanitize=address,undefined)
add_test(NAME hdaudiojack COMMAND hdaudiojack)
