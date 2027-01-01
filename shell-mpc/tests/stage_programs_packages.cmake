# Stages the plugin packages programs_host runs against (the same layout as scripts/stage-theme-content.sh stage_mpc_plugin_package, which accept.py uses):
# Copyright (C) 2026 Safian Szabolcs
# SPDX-License-Identifier: AGPL-3.0-or-later
#   <dir>/with-presets/Safian - VST - SynthyBoy   VST/<lib>, Content/{colors,sizes}.json, Content/presets (all factory presets)
#   <dir>/fewer-presets/...                        the same without the Neuro group (a later package whose list differs)
#   <dir>/preset-files/...                         with-presets and the MPC preset files (Presets/*.xpl), as installed
#   <dir>/no-presets/...                           theme tokens only: the plugin offers "Init" alone
# Arguments: -DLIB=<plugin library> -DSRC=<repo root> -DDIR=<staging directory>
file(REMOVE_RECURSE "${DIR}")
get_filename_component(_lib_name "${LIB}" NAME)
foreach(_kind with-presets fewer-presets preset-files no-presets)
    set(_pkg "${DIR}/${_kind}/Safian - VST - SynthyBoy")
    file(MAKE_DIRECTORY "${_pkg}/VST" "${_pkg}/Content")
    file(COPY "${LIB}" DESTINATION "${_pkg}/VST")
    file(WRITE "${_pkg}/plugin.json" "{}\n")
    file(COPY "${SRC}/components/colors.json" "${SRC}/components/sizes.json" DESTINATION "${_pkg}/Content")
    if(NOT _kind STREQUAL "no-presets")
        file(COPY "${SRC}/content/presets" DESTINATION "${_pkg}/Content")
    endif()
endforeach()
file(COPY "${SRC}/content/browser-presets/" DESTINATION "${DIR}/preset-files/Safian - VST - SynthyBoy/Presets")
file(REMOVE_RECURSE "${DIR}/fewer-presets/Safian - VST - SynthyBoy/Content/presets/Neuro")
