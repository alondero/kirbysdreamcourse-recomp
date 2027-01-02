cmake_minimum_required(VERSION 3.20)
project(KirbyDreamCourseRecomp C CXX)
set(CMAKE_C_STANDARD 11)
set(KDC_BUILD_VERSION "dev" CACHE STRING "Version recorded in the executable")
if(NOT KDC_BUILD_VERSION MATCHES "^[A-Za-z0-9._+-]+$")
    message(FATAL_ERROR "KDC_BUILD_VERSION contains unsupported characters")
endif()
option(KDC_RELEASE_DEFAULTS "Use the guarded timing defaults on direct EXE launch" OFF)
option(KDC_EXPERIMENTAL_STATE "Enable experimental frame-driver save-state support" OFF)
option(KDC_EXPERIMENTAL_RASTER_STATE "Include raster journal in experimental save states" OFF)
option(KDC_EXPERIMENTAL_FIELD_STATE "Include experimental beam field state" OFF)
option(KDC_EXPERIMENTAL_DSP_STATE "Use the isolated incremental DSP state format" OFF)
option(KDC_EXPERIMENTAL_BEAM_HDMA_STATE "Include experimental beam HDMA state" OFF)
option(KDC_EXPERIMENTAL_LATE_NMI_STATE "Include experimental late NMI state" OFF)
option(KDC_EXPERIMENTAL_PPU2_BUS_STATE "Include experimental PPU2 open-bus state" OFF)
option(KDC_EXPERIMENTAL_SPC_C4_STATE "Use the experimental staged SPC MOV state" OFF)
option(KDC_EXPERIMENTAL_AUTOJOY_STATE "Use experimental automatic joypad timing and snapshot identity" OFF)
option(KDC_EXPERIMENTAL_SPC_D4_STATE "Use experimental staged indexed SPC store and snapshot identity" OFF)
option(KDC_EXPERIMENTAL_APU_BOUNDARY_STATE "Use experimental APU queue boundary synchronization and snapshot identity" OFF)
set(SNESRECOMP_ROOT "${CMAKE_SOURCE_DIR}/local/snesrecomp" CACHE PATH "Pinned SNESRecomp checkout")
if(NOT EXISTS "${SNESRECOMP_ROOT}/runner/runner.cmake")
    message(FATAL_ERROR "Pinned SNESRecomp checkout missing; run python tools/setup.py")
endif()
execute_process(COMMAND git -C "${SNESRECOMP_ROOT}" rev-parse HEAD
    OUTPUT_VARIABLE FRAMEWORK_REV OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE GIT_RESULT)
if(NOT GIT_RESULT EQUAL 0 OR NOT FRAMEWORK_REV STREQUAL "147b55e252dcb3e7680a99c7c2f50e7183891844")
    message(FATAL_ERROR "SNESRecomp revision does not match the tested pin")
endif()
set(SNESRECOMP_ENABLE_MODS ON CACHE BOOL "Framework desktop host requires mod support" FORCE)
# Rewind checksums a whole save state every few frames. The framework picks the fast
# implementation only for Windows x64; the values are the same, so use it everywhere.
set(SNESRECOMP_CRC32_IMPL SLICE8 CACHE STRING "IEEE CRC implementation (BYTE or SLICE8)")
include(${SNESRECOMP_ROOT}/runner/runner.cmake)
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ws_shadow.h" KDC_TILE_PROVIDER_API
     REGEX "WsShadowResolveTile8x8" LIMIT_COUNT 1)
if(NOT KDC_TILE_PROVIDER_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-widescreen-tile-provider.patch; tools/setup.ps1 includes it")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ws_shadow.h" KDC_SCENERY_PROVIDER_API
     REGEX "^#define WS_SHADOW_TILE_PROVIDER_LAYERS 3$" LIMIT_COUNT 1)
if(NOT KDC_SCENERY_PROVIDER_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-scenery-provider.patch after the widescreen tile provider patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_OBJECT_PROVIDER_API
     REGEX "PpuSetExtraObjectProvider" LIMIT_COUNT 1)
if(NOT KDC_OBJECT_PROVIDER_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-extra-object-provider.patch; tools/setup.ps1 includes it")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_LAUNCHER_ROM_API
    REGEX "alternate_sha256_hex" LIMIT_COUNT 1)
if(NOT KDC_LAUNCHER_ROM_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-regional-roms.patch; tools/setup.ps1 includes it")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_TILES_API
    REGEX "PpuSetHdTilePolicy" LIMIT_COUNT 1)
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_HD_PRESENT_API
    REGEX "hd_scale" LIMIT_COUNT 1)
if(NOT KDC_HD_TILES_API OR NOT KDC_HD_PRESENT_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-tiles.patch and snesrecomp-hd-present.patch; tools/setup.ps1 includes them")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_ANALOG_INPUT_API
    REGEX "snesrecomp_desktop_analog_input" LIMIT_COUNT 1)
if(NOT KDC_ANALOG_INPUT_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-camera-input.patch; tools/setup.ps1 includes it")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HUD_API
     REGEX "presentationWindows" LIMIT_COUNT 1)
if(NOT KDC_HUD_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hud-presentation.patch; tools/setup.ps1 includes it")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_LAYER_API
    REGEX "PpuSetHdTileContextPolicy" LIMIT_COUNT 1)
if(NOT KDC_HD_LAYER_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-tile-context.patch after the HD tiles patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_PERF_API
    REGEX "PpuPauseHdTiles" LIMIT_COUNT 1)
if(NOT KDC_HD_PERF_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-tile-perf.patch after the HD presentation patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_HD_COMPOSITION_API
     REGEX "draw_hd_frame" LIMIT_COUNT 1)
if(NOT KDC_HD_COMPOSITION_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-composition.patch after the HD performance patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_HITCH_STATS_API
    REGEX "cache_clears" LIMIT_COUNT 1)
if(NOT KDC_HD_HITCH_STATS_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-hitches.patch after the presentation budget patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_RGBA_API
    REGEX "PpuSetHdRgbaSource" LIMIT_COUNT 1)
if(NOT KDC_HD_RGBA_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-rgba.patch after the HD hitches patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_HD_PERF_OPT_API
    REGEX "PpuSetHdRgbaAddressKey" LIMIT_COUNT 1)
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/beam_frame_driver.h" KDC_STATE_ONLY_RASTER_API
    REGEX "snes_beam_frame_driver_draw_ppu_frame_state_only" LIMIT_COUNT 1)
if(NOT KDC_HD_PERF_OPT_API OR NOT KDC_STATE_ONLY_RASTER_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-perf-opt.patch after the transition pacing patch")
endif()
if(NOT EXISTS "${SNESRECOMP_ROOT}/runner/src/snes/ppu_hd_gpu.h")
    message(FATAL_ERROR "Apply patches/snesrecomp-hd-gpu-compose.patch after hd-perf-opt")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_clock.h" KDC_PRESENTATION_BUDGET_API
     REGEX "snes_host_clock_presentation_allowed" LIMIT_COUNT 1)
if(NOT KDC_PRESENTATION_BUDGET_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-presentation-budget.patch after the HD composition patch")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_TRANSITION_PACING_API
     REGEX "frame_speed" LIMIT_COUNT 1)
if(NOT KDC_TRANSITION_PACING_API)
    message(FATAL_ERROR "Apply patches/snesrecomp-transition-pacing.patch after the presentation patches")
endif()
if(ANDROID)
    file(STRINGS "${SNESRECOMP_ROOT}/runner/src/desktop/host_main.h" KDC_ANDROID_LAUNCHER_API
        REGEX "set_gameplay_controls_visible" LIMIT_COUNT 1)
    if(NOT KDC_ANDROID_LAUNCHER_API)
        message(FATAL_ERROR "Apply patches/snesrecomp-android-launcher.patch; tools/setup.py includes it")
    endif()
    add_library(KirbyDreamCourseRecomp SHARED)
    set_target_properties(KirbyDreamCourseRecomp PROPERTIES OUTPUT_NAME main)
    # SDLActivity loads this library. Keep SDL's static JNI bootstrap.
    target_link_options(KirbyDreamCourseRecomp PRIVATE "-Wl,-u,JNI_OnLoad")
else()
    add_executable(KirbyDreamCourseRecomp)
    if(WIN32)
        enable_language(RC)
        target_sources(KirbyDreamCourseRecomp PRIVATE assets/icon/game.rc)
        set_property(SOURCE assets/icon/game.rc APPEND PROPERTY OBJECT_DEPENDS
            "${CMAKE_SOURCE_DIR}/assets/icon/course-hole.ico")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        configure_file(assets/icon/course-hole.png assets/img/course-hole.png COPYONLY)
    endif()
endif()
target_sources(KirbyDreamCourseRecomp PRIVATE ${SNESRECOMP_RUNNER_SOURCES}
    src/main.c src/portrait_layout.c src/host_contract.c src/game_rtl.c src/decomp_sprite_queue.c src/decomp_projection.c src/decomp_sprite_submit.c src/course_view.c src/course_sprites.c src/course_pack.c src/course_pack_runtime.c src/dev_start.c src/practice.c src/hole_editor.c src/hole_import.c src/editor_map.c src/editor_export.c src/editor_canvas.c src/editor_parts.c src/editor_course.c src/editor_ui.c src/editor_view.c src/editor_orbit.c src/editor_pointer.c src/editor_pointer_host.c src/practice_draw.c src/replay_format.c src/replay.c src/replay_draw.c src/casual_rules.c src/progress_save.c src/hole_retry.c src/audio_tempo.c src/audio_decoder.c src/audio_pack.c src/pack_reader.c src/model_pack.c src/ball_forms.c src/course_3d_props.c src/course_props.c src/game_models.c src/audio_music.c src/game_audio.c src/player_cosmetics.c src/character_archetypes.c src/window_ui.c src/window_screens.c src/window_host.c src/input_glyphs.c src/ingame_overlay.c src/look_offer.c src/ball_art.c src/ball_figure.c src/card_ride.c src/card_ride_host.c src/stage_pose.c src/stage_picture.c src/stage_capture.c src/stage_backdrop.c src/stage_motion.c src/stage_paint.c src/stage_host.c src/front_tools.c src/front_card.c src/front_title.c src/front_map.c src/front_host.c src/portrait_art.c src/character_select.c src/character_select_host.c src/modern_hud_state.c src/modern_hud_draw.c src/modern_hud_host.c src/course_flyover.c src/course_flyover_host.c src/photo_mode.c src/photo_mode_host.c src/career_stats.c src/career_stats_host.c src/career_stats_screen.c src/course_share_code.c src/share_host.c src/daily_challenge.c src/daily_host.c src/community_hub.c src/community_host.c src/gen_stubs.c
    src/decomp_guest.c src/decomp_stage4_entries.c src/decomp_player_state.c src/decomp_task_scheduler.c src/decomp_upload_queue.c src/decomp_sprite_finish.c src/decomp_camera_scroll.c src/decomp_enemy_effects.c src/decomp_course_flow.c
    src/decomp_ball_physics.c src/decomp_obstacle.c src/decomp_special_floors.c src/decomp_aim_controls.c
  src/decomp_aim_preview.c src/decomp_frame_core.c src/decomp_math.c src/decomp_script_vm.c src/decomp_sound.c
    src/recovered_entries.c src/flow_points.c
    src/course_camera.c src/course_geometry.c src/course_collision.c src/course_orbit.c src/course_camera_host.c src/course_hud.c
    src/course_orbit_correspondence.c
    src/course_trajectory.c
    src/shot_preview.c
    src/host_haptics.c src/game_haptics.c src/game_effects.c
    src/course_lighting.c src/course_skybox.c src/course_particles.c src/course_trails.c
    src/aim_steer.c src/aim_controller.c src/aim_modern_input.c
    src/course_sprite_view.c src/cpu_opponent.c src/cpu_plan.c src/cpu_preview.c src/cpu_seat.c src/cpu_label.c
    src/hd_scaler.c src/hd_tile_source.c src/hd_textures.c src/hd_pack.c src/course_checker.c
    src/course_terrain.c src/hd_image.c src/host_parallel.c src/transitions.c
    src/rom_region.c src/regional_scenes.c src/kdc_config.c
    src/netplay.c src/netplay_setup.c src/netplay_courses.c src/netplay_match.c src/netplay_script.c)
# Recovered units that off-screen runs use too, compiled again without clocks: src/offscreen.h.
# After a change here, run tools/build_offscreen_names.py. course_flow must stay out: the
# planner watches PCs that it owns, and only interpreted code can be watched.
set(KDC_OFFSCREEN_UNITS
    math ball_physics special_floors aim_preview player_state obstacle shot abilities reactions
    task_scheduler task_helpers actor_engine script_vm frame_core sprite_finish upload_queue
    camera_scroll camera_follow status_bar ball_picture course_foes enemy_effects battle_minions
    gordos color_tasks scenery_animation)
list(TRANSFORM KDC_OFFSCREEN_UNITS REPLACE "(.+)" "src/decomp_\\1.c" OUTPUT_VARIABLE KDC_OFFSCREEN_SOURCES)
add_library(kdc_offscreen OBJECT src/offscreen.c ${KDC_OFFSCREEN_SOURCES})
target_compile_definitions(kdc_offscreen PRIVATE KDC_OFFSCREEN
    $<TARGET_PROPERTY:KirbyDreamCourseRecomp,COMPILE_DEFINITIONS>)
target_include_directories(kdc_offscreen PRIVATE
    $<TARGET_PROPERTY:KirbyDreamCourseRecomp,INCLUDE_DIRECTORIES>)
target_compile_options(kdc_offscreen PRIVATE $<TARGET_PROPERTY:KirbyDreamCourseRecomp,COMPILE_OPTIONS>)
set_target_properties(kdc_offscreen PROPERTIES POSITION_INDEPENDENT_CODE ON) # Android links a library
target_sources(KirbyDreamCourseRecomp PRIVATE $<TARGET_OBJECTS:kdc_offscreen>)
snesrecomp_rom_identity(KirbyDreamCourseRecomp ${CMAKE_SOURCE_DIR}/rom_identity.txt)
set(KDC_GENERATED_DIR "${CMAKE_SOURCE_DIR}/generated" CACHE PATH "Local generated game code")
set(KDC_FUNCTIONS_DIR "${CMAKE_SOURCE_DIR}/recomp" CACHE PATH "Local generated function declarations")
snesrecomp_target_generated_code(KirbyDreamCourseRecomp "${KDC_GENERATED_DIR}")
# The index of the scene units, and C for code that no unit owns. tools/scene_lifter writes
# them from the ROM; without them the interpreter runs the scenes.
file(GLOB KDC_SCENE_SOURCES CONFIGURE_DEPENDS "${KDC_GENERATED_DIR}/scenes/*.c")
if(KDC_SCENE_SOURCES)
    # The units with a KdcRoutine table. The generated index lists the same ones: the scene
    # lifter refuses a table that it cannot read (maintained_scenes in ownership.py).
    file(GLOB KDC_MAINTAINED_SCENES CONFIGURE_DEPENDS src/decomp_*.c)
    foreach(KDC_UNIT IN LISTS KDC_MAINTAINED_SCENES)
        file(STRINGS ${KDC_UNIT} KDC_UNIT_TABLE REGEX "^const KdcRoutine " LIMIT_COUNT 1)
        if(NOT KDC_UNIT_TABLE)
            list(REMOVE_ITEM KDC_MAINTAINED_SCENES ${KDC_UNIT})
        endif()
    endforeach()
    target_sources(KirbyDreamCourseRecomp PRIVATE src/scene_entries.c ${KDC_MAINTAINED_SCENES} ${KDC_SCENE_SOURCES})
    target_include_directories(KirbyDreamCourseRecomp PRIVATE "${KDC_GENERATED_DIR}/scenes")
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_SCENES=1)
endif()
snesrecomp_target_mod_catalog(KirbyDreamCourseRecomp ${CMAKE_SOURCE_DIR}/mods/preloaded)
target_include_directories(KirbyDreamCourseRecomp PRIVATE ${SNESRECOMP_RUNNER_INCLUDE_DIRS}
    ${SNESRECOMP_ROOT}/runner/src/desktop ${CMAKE_SOURCE_DIR}/src ${KDC_FUNCTIONS_DIR})
target_link_libraries(KirbyDreamCourseRecomp PRIVATE ${SNESRECOMP_RUNNER_LIBRARIES})
if(NOT WIN32)
    # src/host_parallel.c uses POSIX threads; Windows uses the Win32 API.
    find_package(Threads REQUIRED)
    target_link_libraries(KirbyDreamCourseRecomp PRIVATE Threads::Threads)
endif()
execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" rev-parse HEAD
    OUTPUT_VARIABLE KDC_SOURCE_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE KDC_REVISION_RESULT ERROR_QUIET)
if(NOT KDC_REVISION_RESULT EQUAL 0 OR NOT KDC_SOURCE_REVISION)
    set(KDC_SOURCE_REVISION "unknown")
endif()
execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" status --porcelain
    OUTPUT_VARIABLE KDC_SOURCE_DIRTY OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE KDC_DIRTY_RESULT ERROR_QUIET)
if(KDC_DIRTY_RESULT EQUAL 0 AND KDC_SOURCE_DIRTY)
    string(APPEND KDC_SOURCE_REVISION "-dirty")
endif()
target_compile_definitions(KirbyDreamCourseRecomp PRIVATE
    SNES_GAME_VERSION="${KDC_BUILD_VERSION}" SNES_GAME_TITLE="Kirby Dream Course"
    SNES_GAME_REVISION="${KDC_SOURCE_REVISION}")
if(KDC_RELEASE_DEFAULTS)
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_RELEASE_DEFAULTS=1)
endif()
if(KDC_EXPERIMENTAL_STATE)
    file(STRINGS "${SNESRECOMP_ROOT}/runner/src/beam_frame_driver.h" KDC_BEAM_STATE_API
         REGEX "snes_beam_frame_driver_get_state" LIMIT_COUNT 1)
    if(NOT KDC_BEAM_STATE_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_STATE requires the beam-state experiment patch")
    endif()
    file(STRINGS "${SNESRECOMP_ROOT}/runner/src/common_rtl.h" KDC_STATE_PREFLIGHT_API
         REGEX "RtlValidateExecutionState" LIMIT_COUNT 1)
    if(NOT KDC_STATE_PREFLIGHT_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_STATE requires the state-preflight experiment patch")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_STATE=1)
endif()
if(KDC_EXPERIMENTAL_RASTER_STATE)
    if(NOT KDC_EXPERIMENTAL_STATE)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_RASTER_STATE requires KDC_EXPERIMENTAL_STATE")
    endif()
    file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_RASTER_STATE_API
         REGEX "ppu_rasterSnapshotCapture" LIMIT_COUNT 1)
    if(NOT KDC_RASTER_STATE_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_RASTER_STATE requires the raster-state experiment patch")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_RASTER_STATE=1)
endif()
if(KDC_EXPERIMENTAL_FIELD_STATE)
    if(NOT KDC_EXPERIMENTAL_RASTER_STATE)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_FIELD_STATE requires KDC_EXPERIMENTAL_RASTER_STATE")
    endif()
    file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/snes.c" KDC_FIELD_TIMING_API
         REGEX "EXPERIMENT-field-beam" LIMIT_COUNT 1)
    if(NOT KDC_FIELD_TIMING_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_FIELD_STATE requires the field timing experiment")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_FIELD_STATE=1)
endif()
# The incremental DSP changes the guest snapshot layout. Never build a
# patched DSP with the ordinary snapshot identity, or vice versa.
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/dsp.h" KDC_INCREMENTAL_DSP_API
     REGEX "brrRing" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_DSP_STATE)
    if(NOT KDC_EXPERIMENTAL_FIELD_STATE)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_DSP_STATE requires KDC_EXPERIMENTAL_FIELD_STATE")
    endif()
    if(NOT KDC_INCREMENTAL_DSP_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_DSP_STATE requires the incremental DSP patch")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_DSP_STATE=1)
elseif(KDC_INCREMENTAL_DSP_API)
    message(FATAL_ERROR "The incremental DSP patch requires KDC_EXPERIMENTAL_DSP_STATE")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/beam_frame_driver.h" KDC_BEAM_HDMA_STATE_API
     REGEX "snes_beam_frame_driver_get_hdma_event" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_BEAM_HDMA_STATE)
    if(NOT KDC_EXPERIMENTAL_DSP_STATE OR NOT KDC_BEAM_HDMA_STATE_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_BEAM_HDMA_STATE requires the DSP and beam HDMA experiments")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_BEAM_HDMA_STATE=1)
elseif(KDC_BEAM_HDMA_STATE_API)
    message(FATAL_ERROR "The beam HDMA patch requires KDC_EXPERIMENTAL_BEAM_HDMA_STATE")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/snes.h" KDC_LATE_NMI_API
     REGEX "lateNmiDue" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_LATE_NMI_STATE)
    if(NOT KDC_EXPERIMENTAL_BEAM_HDMA_STATE OR NOT KDC_LATE_NMI_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_LATE_NMI_STATE requires the beam HDMA and late NMI experiments")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_LATE_NMI_STATE=1)
elseif(KDC_LATE_NMI_API)
    message(FATAL_ERROR "The late NMI patch requires KDC_EXPERIMENTAL_LATE_NMI_STATE")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/ppu.h" KDC_PPU2_BUS_API
     REGEX "ppu2OpenBus" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_PPU2_BUS_STATE)
    if(NOT KDC_EXPERIMENTAL_LATE_NMI_STATE OR NOT KDC_PPU2_BUS_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_PPU2_BUS_STATE requires the late NMI and PPU2 bus experiments")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_PPU2_BUS_STATE=1)
elseif(KDC_PPU2_BUS_API)
    message(FATAL_ERROR "The PPU2 bus patch requires KDC_EXPERIMENTAL_PPU2_BUS_STATE")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/apu.c" KDC_SPC_C4_API
     REGEX "EXPERIMENT-spc-c4-phase" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_SPC_C4_STATE)
    if(NOT KDC_EXPERIMENTAL_PPU2_BUS_STATE OR NOT KDC_SPC_C4_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_SPC_C4_STATE requires PPU2 state and the SPC C4 experiment")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_SPC_C4_STATE=1)
elseif(KDC_SPC_C4_API)
    message(FATAL_ERROR "The SPC C4 patch requires KDC_EXPERIMENTAL_SPC_C4_STATE")
endif()
# The changed auto-read semantics require an isolated snapshot identity.
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/snes.c" KDC_AUTOJOY_BEAM_API
     REGEX "EXPERIMENT-autojoy-phase" LIMIT_COUNT 1)
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/joypad.c" KDC_AUTOJOY_LATCH_API
     REGEX "EXPERIMENT-autojoy-latch" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_AUTOJOY_STATE)
    if(NOT KDC_EXPERIMENTAL_PPU2_BUS_STATE OR KDC_EXPERIMENTAL_SPC_C4_STATE OR
       NOT KDC_AUTOJOY_BEAM_API OR NOT KDC_AUTOJOY_LATCH_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_AUTOJOY_STATE requires PPU2 state and both autojoy patches; SPC C4 combination is unqualified")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_AUTOJOY_STATE=1)
elseif(KDC_AUTOJOY_BEAM_API OR KDC_AUTOJOY_LATCH_API)
    message(FATAL_ERROR "The automatic joypad experiment requires KDC_EXPERIMENTAL_AUTOJOY_STATE")
endif()
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/apu.c" KDC_SPC_D4_API
     REGEX "EXPERIMENT-spc-d4-phase" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_SPC_D4_STATE)
    if(NOT KDC_EXPERIMENTAL_AUTOJOY_STATE OR KDC_EXPERIMENTAL_SPC_C4_STATE OR NOT KDC_SPC_D4_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_SPC_D4_STATE requires autojoy state and the SPC D4 patch; SPC C4 combination is unqualified")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_SPC_D4_STATE=1)
elseif(KDC_SPC_D4_API)
    message(FATAL_ERROR "The SPC D4 patch requires KDC_EXPERIMENTAL_SPC_D4_STATE")
endif()
# Port-event ordering is part of snapshot semantics even though its layout
# is unchanged. Keep this experiment isolated from ordinary guarded states.
file(STRINGS "${SNESRECOMP_ROOT}/runner/src/snes/apu.c" KDC_APU_BOUNDARY_API
     REGEX "EXPERIMENT-apu-boundary-sync" LIMIT_COUNT 1)
if(KDC_EXPERIMENTAL_APU_BOUNDARY_STATE)
    if(NOT KDC_EXPERIMENTAL_SPC_D4_STATE OR NOT KDC_APU_BOUNDARY_API)
        message(FATAL_ERROR "KDC_EXPERIMENTAL_APU_BOUNDARY_STATE requires SPC D4 state and the APU boundary patch")
    endif()
    target_compile_definitions(KirbyDreamCourseRecomp PRIVATE KDC_EXPERIMENTAL_APU_BOUNDARY_STATE=1)
elseif(KDC_APU_BOUNDARY_API)
    message(FATAL_ERROR "The APU boundary patch requires KDC_EXPERIMENTAL_APU_BOUNDARY_STATE")
endif()
snesrecomp_target_sdl(KirbyDreamCourseRecomp)
snesrecomp_target_desktop_host(KirbyDreamCourseRecomp)
if(NOT ANDROID)
    snesrecomp_target_shader_presets(KirbyDreamCourseRecomp)
endif()
if(NOT ANDROID)
    # This game's own presets go into the same catalog: docs/display-shaders.md.
    file(GLOB_RECURSE KDC_SHADER_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders/*")
    set_property(TARGET KirbyDreamCourseRecomp APPEND PROPERTY LINK_DEPENDS ${KDC_SHADER_PRESETS})
    add_custom_command(TARGET KirbyDreamCourseRecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/shaders"
            "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/assets/shaders" VERBATIM)
endif()
if(NOT ANDROID)
    target_sources(KirbyDreamCourseRecomp PRIVATE src/hd_gpu.c src/course_orbit_gpu.c src/course_orbit_hw.c
        src/gpu_overlay.c src/photo_lens.c)
    add_executable(kdc_hd_gpu_fixture EXCLUDE_FROM_ALL tests/hd_tiles_test.c src/hd_gpu.c
        "${SNESRECOMP_ROOT}/runner/src/snes/ws_shadow.c"
        "${SNESRECOMP_ROOT}/runner/src/snes/ppu_legacy.c")
    target_compile_definitions(kdc_hd_gpu_fixture PRIVATE KDC_TEST_GPU_HD=1)
    # Two renderers, course_orbit_gpu.c and course_orbit_hw.c, and the same scenes for both.
    foreach(renderer IN ITEMS gpu hw)
        add_executable(kdc_orbit_${renderer}_fixture EXCLUDE_FROM_ALL tests/course_orbit_render_test.c
            src/course_camera.c src/course_geometry.c src/course_sprite_view.c src/hd_tile_source.c
            src/hd_scaler.c src/course_checker.c src/course_terrain.c src/hd_image.c src/host_parallel.c
            src/course_orbit.c src/course_orbit_correspondence.c src/course_trajectory.c src/course_hud.c
            src/course_orbit_gpu.c src/course_orbit_hw.c src/hd_gpu.c src/course_lighting.c src/course_skybox.c
            src/course_particles.c src/course_trails.c src/player_cosmetics.c
            src/ball_forms.c src/course_props.c src/course_3d_props.c src/model_pack.c src/pack_reader.c)
        target_compile_definitions(kdc_orbit_${renderer}_fixture PRIVATE KDC_TEST_GPU_ORBIT=1)
        if(NOT WIN32)
            target_link_libraries(kdc_orbit_${renderer}_fixture PRIVATE Threads::Threads)
        endif()
    endforeach()
    add_executable(kdc_diorama_gpu_fixture EXCLUDE_FROM_ALL tests/diorama_gpu_test.c
        src/course_camera.c src/course_orbit_gpu.c src/course_orbit_hw.c src/course_lighting.c src/course_skybox.c
        src/course_particles.c src/course_trails.c src/course_trajectory.c src/course_geometry.c
        src/course_3d_props.c)
    target_compile_definitions(kdc_orbit_hw_fixture PRIVATE KDC_TEST_ORBIT_HW=1)
    add_executable(kdc_shader_gpu_fixture EXCLUDE_FROM_ALL tests/shader_presets_gpu_test.c
        "${SNESRECOMP_ROOT}/runner/src/util.c")
    snesrecomp_target_glsl_shader(kdc_shader_gpu_fixture)
    foreach(fixture IN ITEMS kdc_hd_gpu_fixture kdc_orbit_gpu_fixture kdc_orbit_hw_fixture
            kdc_diorama_gpu_fixture kdc_shader_gpu_fixture)
        target_sources(${fixture} PRIVATE "${SNESRECOMP_ROOT}/third_party/gl_core/gl_core_3_1.c")
        target_include_directories(${fixture} PRIVATE src
            "${SNESRECOMP_ROOT}/runner/src" "${SNESRECOMP_ROOT}/third_party/gl_core")
        target_compile_options(${fixture} PRIVATE -UNDEBUG -ffunction-sections -fdata-sections)
        target_link_options(${fixture} PRIVATE -Wl,--gc-sections)
        target_link_libraries(${fixture} PRIVATE OpenGL::GL)
        snesrecomp_target_sdl(${fixture})
    endforeach()
endif()

# The framework owns the host; games select and pin the shared launcher UI.
include(FetchContent)
set(KDC_RECOMP_UI_REV "3f1d6f122a58823614abce14f5b86f4d165a629c" CACHE INTERNAL "Pinned recomp-ui revision" FORCE)
FetchContent_Declare(kdc_recomp_ui
    GIT_REPOSITORY https://github.com/RetroPortingToolKit/recomp-ui.git
    GIT_TAG ${KDC_RECOMP_UI_REV}
    GIT_SUBMODULES ""
    # Consume its helper only; the top-level project builds standalone demos.
    SOURCE_SUBDIR cmake)
FetchContent_MakeAvailable(kdc_recomp_ui)
# Built-in providers hide external package management. Android borrows the SDLActivity window.
set(KDC_UI_PATCHES recomp-ui-builtin-settings.patch recomp-ui-resource-status.patch
    recomp-ui-resource-clear-status.patch recomp-ui-regional-saves.patch
    recomp-ui-welcome-choice.patch)
if(ANDROID)
    list(APPEND KDC_UI_PATCHES recomp-ui-android-launcher.patch)
endif()
set(KDC_UI_PATCH_FILES)
foreach(KDC_UI_PATCH_NAME IN LISTS KDC_UI_PATCHES)
    list(APPEND KDC_UI_PATCH_FILES "${CMAKE_SOURCE_DIR}/patches/${KDC_UI_PATCH_NAME}")
endforeach()
include("${CMAKE_SOURCE_DIR}/tools/recomp_ui_patch.cmake")
set(KDC_UI_PATCH_SOURCE_MODE)
if(FETCHCONTENT_SOURCE_DIR_KDC_RECOMP_UI)
    set(KDC_UI_PATCH_SOURCE_MODE USE_WORKING_TREE)
endif()
kdc_prepare_recomp_ui(KDC_RECOMP_UI_PATCHED_ROOT
    ${KDC_UI_PATCH_SOURCE_MODE}
    SOURCE_DIR "${kdc_recomp_ui_SOURCE_DIR}"
    REVISION "${KDC_RECOMP_UI_REV}"
    OUTPUT_ROOT "${CMAKE_BINARY_DIR}/kdc-recomp-ui"
    PATCHES ${KDC_UI_PATCH_FILES})
set(RECOMP_UI_ROOT "${KDC_RECOMP_UI_PATCHED_ROOT}" CACHE PATH "Pinned launcher UI" FORCE)
include("${RECOMP_UI_ROOT}/recomp_ui.cmake")
recomp_target_launcher_ui(KirbyDreamCourseRecomp CONSOLE snes)
# Online play uses the framework's recomp-net lobby/transport. ICE is required
# for WAN peers; rollback is included by this helper and remains the session default,
# with SNES_NET_MODE=delay as the runtime lockstep fallback.
# KDC_NETPLAY_ICE=OFF is for builds that cannot fetch libjuice; LAN play remains.
option(KDC_NETPLAY_ICE "Build WAN netplay transport (downloads libjuice)" ON)
set(SNESRECOMP_NET_ICE ${KDC_NETPLAY_ICE} CACHE BOOL "Enable ICE/libjuice transport in recomp-net" FORCE)
snesrecomp_enable_recomp_net(KirbyDreamCourseRecomp)
target_sources(KirbyDreamCourseRecomp PRIVATE src/launcher_settings.c)

# Upstream stages chrome and fonts, but leaves notice staging to consumers.
add_custom_command(TARGET KirbyDreamCourseRecomp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RECOMP_UI_ROOT}/LICENSE"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui/LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RECOMP_UI_ROOT}/src/third_party/imgui/LICENSE.txt"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui/ImGui.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RECOMP_UI_ROOT}/assets/common/fonts/NOTICE.md"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui/fonts.md"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RECOMP_UI_ROOT}/assets/common/img/NOTICE.md"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui/images.md"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/licenses/recomp-ui"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-ui"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-net"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNESRECOMP_RECOMP_NET_ROOT}/LICENSE"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/recomp-net/LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/retcomm-rbengine"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SNESRECOMP_RBENGINE_ROOT}/LICENSE"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/retcomm-rbengine/LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/licenses/fredoka"
        "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/fredoka"
    VERBATIM)

if(EXISTS "${CMAKE_BINARY_DIR}/_deps/libjuice-src/LICENSE")
    add_custom_command(TARGET KirbyDreamCourseRecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/libjuice"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/_deps/libjuice-src/LICENSE"
            "$<TARGET_FILE_DIR:KirbyDreamCourseRecomp>/licenses/libjuice/LICENSE.txt"
        VERBATIM)
endif()

if(ANDROID)
    # The pinned UI uses SDL2's spelling of the Android storage getter.
    set_property(SOURCE "${RECOMP_UI_ROOT}/src/common/backends/imgui/launcher_imgui.cpp"
        APPEND PROPERTY COMPILE_DEFINITIONS SDL_ENABLE_OLD_NAMES)
    set(RUI_ASSETS "${RECOMP_UI_ROOT}/assets")
    include("${RECOMP_UI_ROOT}/cmake/recomp_ui_assets.cmake")
    _recomp_ui_stage_assets(KirbyDreamCourseRecomp snes)
    FetchContent_GetProperties(SDL3 SOURCE_DIR KDC_SDL_SOURCE)
    set(KDC_APK "${CMAKE_BINARY_DIR}/apk")
    add_custom_command(TARGET KirbyDreamCourseRecomp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${KDC_APK}/jniLibs/${ANDROID_ABI}"
        COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:KirbyDreamCourseRecomp>" "${KDC_APK}/jniLibs/${ANDROID_ABI}/libmain.so"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${KDC_SDL_SOURCE}/android-project/app/src/main/java" "${KDC_APK}/sdl-java"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/assets" "${KDC_APK}/assets/assets"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/licenses" "${KDC_APK}/assets/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/LICENSE.snesrecomp"
            "${CMAKE_SOURCE_DIR}/LICENSE.SDL3.txt" "${CMAKE_SOURCE_DIR}/THIRD_PARTY_ATTRIBUTION.md" "${KDC_APK}/assets/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_ANDROID_NDK}/NOTICE" "${KDC_APK}/assets/licenses/NDK.txt"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_ANDROID_NDK}/NOTICE.toolchain" "${KDC_APK}/assets/licenses/NDK-toolchain.txt"
        VERBATIM)
endif()
