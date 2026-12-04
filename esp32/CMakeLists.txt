# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

cmake_minimum_required(VERSION 3.16)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/project.cmake")
project(muse-gadget)
include("${CMAKE_CURRENT_LIST_DIR}/cmake/validate_config.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/cmake/esp_lvgl_adapter_fix.cmake")   # its pause handshake (AGENTS.md)

# Restore -O2 on LVGL drawing/refresh and software AES under the 1.75C Korean -Os base profile.
if(CONFIG_MUSE_BOARD_WAVESHARE_S3_175C AND CONFIG_MUSE_LANGUAGE_KOREAN)
    if(TARGET __idf_lvgl__lvgl)
        get_target_property(_lvgl_srcs __idf_lvgl__lvgl SOURCES)
        foreach(_src IN LISTS _lvgl_srcs)
            if(_src MATCHES "(^|/)(lv_refr\\.c|draw/sw/.*\\.c)$")
                set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "-O2")
            endif()
        endforeach()
    endif()
    foreach(_tls_tgt IN ITEMS __idf_mbedtls __idf_tfpsacrypto)
        if(TARGET "${_tls_tgt}")
            get_target_property(_tls_srcs "${_tls_tgt}" SOURCES)
            foreach(_src IN LISTS _tls_srcs)
                if(_src MATCHES "(^|/)aes\\.c$")
                    set_source_files_properties("${_src}" PROPERTIES COMPILE_OPTIONS "-O2")
                endif()
            endforeach()
        endif()
    endforeach()
endif()
