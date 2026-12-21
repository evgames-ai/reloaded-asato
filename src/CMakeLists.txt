cmake_minimum_required(VERSION 3.25)
project(StandaloneReconstruction VERSION 0.1.3 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>")
endif()
get_filename_component(RECONSTRUCTION_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(JUCE_DIR "${RECONSTRUCTION_ROOT}/.work/deps/JUCE" CACHE PATH "Existing pinned JUCE checkout")
add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

add_library(RecoveredDsp STATIC dsp/RecoveredGain.cpp dsp/RecoveredRingDelay.cpp
    dsp/NativeSignalPath.cpp dsp/NativeAudioAdapter.cpp
    dsp/RecoveredGainMonoCore.cpp dsp/RecoveredEqLeaf.cpp dsp/RecoveredFilterMath.cpp dsp/RecoveredFilterCoefficients.cpp
    dsp/amps/RecoveredAmpNetwork.cpp dsp/amps/RecoveredD30.cpp dsp/amps/RecoveredAmpPower.cpp
    dsp/amps/RecoveredD30Mono.cpp dsp/amps/RecoveredStar.cpp
    dsp/amps/RecoveredLeadNetwork.cpp dsp/amps/RecoveredLeadStages.cpp
    dsp/amps/RecoveredLeadAlternate.cpp dsp/amps/RecoveredLeadMono.cpp dsp/amps/RecoveredParameterMapping.cpp dsp/amps/RecoveredAmpCombo.cpp
    dsp/amps/RecoveredAmpResampling.cpp
    dsp/amps/RecoveredAmpParameter.cpp dsp/amps/RecoveredAutomatedAmpCombo.cpp
    dsp/eq/RecoveredDynamicEq.cpp dsp/eq/RecoveredStereoEq.cpp dsp/eq/RecoveredEqLifecycle.cpp
    dsp/cab/RecoveredStockCab.cpp dsp/cab/RecoveredCabChannel.cpp dsp/cab/RecoveredCabMic.cpp
    dsp/cab/RecoveredCabFIR.cpp dsp/cab/RecoveredCabIR.cpp
    dsp/cab/RecoveredCustomCab.cpp
    dsp/cab/RecoveredCustomIRPreparation.cpp dsp/cab/RecoveredCustomIRMath.cpp
    dsp/cab/RecoveredCabRoom.cpp dsp/cab/RecoveredCabPower.cpp dsp/cab/RecoveredRoomLayer.cpp
    dsp/cab/RecoveredRoomNetwork.cpp dsp/cab/RecoveredRoomPrepare.cpp dsp/cab/RecoveredRoomFDN.cpp dsp/cab/RecoveredRoomPrimitives.cpp
    dsp/drives/RecoveredDriveRecurrent.cpp dsp/drives/RecoveredDrive1981.cpp
    dsp/drives/RecoveredDrive1981Mono.cpp dsp/drives/RecoveredDriveNeuralBackend.cpp
    dsp/drives/RecoveredProtein.cpp dsp/drives/RecoveredProteinActive.cpp dsp/drives/RecoveredProteinMono.cpp
    dsp/compressor/RecoveredCompNetwork.cpp dsp/compressor/RecoveredCompModel.cpp
    dsp/compressor/RecoveredCrtTanh.cpp dsp/compressor/RecoveredCompFilters.cpp
    dsp/compressor/RecoveredCompMono.cpp dsp/compressor/RecoveredCompNeuralBackend.cpp
    dsp/gate/RecoveredInputGate.cpp
    dsp/tuner/RecoveredTuner.cpp
    dsp/metronome/RecoveredMetronome.cpp dsp/metronome/RecoveredMetronomeSamples.cpp dsp/metronome/RecoveredMetronomeClock.cpp
    dsp/transpose/RecoveredTransposePrimitives.cpp dsp/transpose/RecoveredTransposeKernel.cpp
    dsp/transpose/RecoveredTranspose.cpp
    dsp/mod/RecoveredModDelay.cpp dsp/mod/RecoveredModControl.cpp dsp/mod/RecoveredModTremolo.cpp
    dsp/mod/RecoveredModChorus.cpp dsp/mod/RecoveredModMono.cpp dsp/mod/RecoveredModMapping.cpp
    dsp/mod/RecoveredModClock.cpp dsp/mod/mac/RecoveredMacModClock.cpp
    dsp/mod/mac/RecoveredMacModTremoloClock.cpp
    dsp/mod/mac/RecoveredMacModChorusControl.cpp
    dsp/mod/mac/RecoveredMacModChorusAudioPrimitives.cpp dsp/mod/mac/RecoveredMacModChorusAudio.cpp
    dsp/mod/mac/RecoveredMacModChorusPreparation.cpp dsp/mod/mac/RecoveredMacModChorusLifecycle.cpp
    dsp/mod/RecoveredModChorusLifecycle.cpp dsp/mod/RecoveredModInitialSelection.cpp
    dsp/doubler/RecoveredDoubler.cpp dsp/doubler/RecoveredDoublerPrimitives.cpp
    dsp/doubler/RecoveredDoublerDetector.cpp dsp/doubler/RecoveredDoublerCore.cpp
    dsp/doubler/RecoveredDoublerPreparation.cpp
    dsp/doubler/RecoveredDoublerGraphMute.cpp
    dsp/timefx/RecoveredEarlyReflections.cpp dsp/timefx/tape/RecoveredTapeModulation.cpp
    dsp/timefx/tape/RecoveredTapePrimitives.cpp dsp/timefx/tape/RecoveredTapePreparation.cpp
    dsp/timefx/tape/RecoveredTapeHeads.cpp dsp/timefx/tape/RecoveredTapeSaturationNetwork.cpp
    dsp/timefx/tape/RecoveredTapeSaturation.cpp dsp/timefx/tape/RecoveredTapeControls.cpp
    dsp/timefx/tape/RecoveredTapeController.cpp dsp/timefx/tape/RecoveredTapeCore.cpp
    dsp/timefx/tape/RecoveredTapeLifecycle.cpp dsp/timefx/tape/RecoveredTapeDelayLifecycle.cpp
    dsp/timefx/tape/RecoveredTapeDelay.cpp
    dsp/timefx/tape/tap/RecoveredTapSquare.cpp
    dsp/timefx/tape/tap/RecoveredTapEstimator.cpp dsp/timefx/tape/tap/RecoveredTapMath.cpp dsp/timefx/tape/tap/RecoveredGuiTap.cpp
    dsp/timefx/late/RecoveredLatePrimitives.cpp dsp/timefx/late/RecoveredLateNetworkA.cpp
    dsp/timefx/late/RecoveredLateNetworkB.cpp dsp/timefx/late/RecoveredLatePreparation.cpp
    dsp/timefx/late/RecoveredReverbProcessing.cpp dsp/timefx/late/RecoveredReverbProfiles.cpp
    dsp/timefx/late/RecoveredReverbControls.cpp
    dsp/timefx/late/RecoveredReverb.cpp)
target_include_directories(RecoveredDsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/dsp" "${CMAKE_CURRENT_SOURCE_DIR}")
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    target_sources(RecoveredDsp PRIVATE dsp/compressor/mac/RecoveredMacCompNumerics.cpp
        dsp/compressor/mac/RecoveredMacCompBiquad.cpp)
    set_property(SOURCE dsp/compressor/mac/RecoveredMacCompBiquad.cpp APPEND PROPERTY
        COMPILE_OPTIONS -frounding-math)
    target_sources(RecoveredDsp PRIVATE
        dsp/drives/mac/RecoveredMacDrive1981Numerics.cpp
        dsp/drives/mac/RecoveredMacProteinConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp)
    set_property(SOURCE dsp/drives/RecoveredDriveNeuralBackend.cpp
        dsp/drives/mac/RecoveredMacDrive1981Numerics.cpp
        dsp/drives/mac/RecoveredMacProteinConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp APPEND PROPERTY
        COMPILE_OPTIONS -frounding-math)
    set_property(SOURCE dsp/compressor/mac/RecoveredMacCompNumerics.cpp APPEND PROPERTY
        COMPILE_OPTIONS -frounding-math)
    set_property(SOURCE dsp/compressor/RecoveredCompNeuralBackend.cpp APPEND PROPERTY
        COMPILE_OPTIONS -frounding-math -fno-builtin-tanhf)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(RecoveredDsp PUBLIC -fno-fast-math -ffp-contract=off)
    set_property(SOURCE dsp/mod/mac/RecoveredMacModChorusPreparation.cpp
        dsp/mod/mac/RecoveredMacModChorusLifecycle.cpp APPEND PROPERTY
        COMPILE_OPTIONS -fno-builtin-__exp10f -fno-builtin-tanf)
elseif(MSVC)
    target_compile_options(RecoveredDsp PUBLIC /fp:precise)
endif()

add_library(RecoveredMidiCore STATIC app/midi/core/RecoveredMidiCore.cpp app/midi/learn/RecoveredMidiLearn.cpp)
add_library(RecoveredMidiParameters STATIC app/midi/parameters/RecoveredMidiParameters.cpp)
target_link_libraries(RecoveredMidiParameters PUBLIC RecoveredDsp)
add_library(RecoveredMidiStorage STATIC app/midi/storage/RecoveredMidiMap.cpp
    app/midi/storage/CompileMidiRoute.cpp app/midi/storage/RecoveredPresetKey.cpp)
target_compile_definitions(RecoveredMidiStorage PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RecoveredMidiStorage PUBLIC RecoveredMidiCore RecoveredMidiParameters juce::juce_data_structures)
add_library(NativeMidiHost STATIC app/midi/host/NativeMidiPresetLibrary.cpp)
target_link_libraries(NativeMidiHost PUBLIC RecoveredMidiStorage)

set(RELOADED_FONT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts")
set(RELOADED_ICON_FILE "${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/ndpsp-reloaded-icon-v1.png")
juce_add_binary_data(ReloadedInterfaceAssets HEADER_NAME ReloadedInterfaceData.h
    NAMESPACE ReloadedInterfaceData SOURCES
    "${RELOADED_ICON_FILE}"
    "${RELOADED_FONT_DIR}/IBMPlexSans-Regular.ttf"
    "${RELOADED_FONT_DIR}/IBMPlexSans-Medium.ttf"
    "${RELOADED_FONT_DIR}/Montserrat-SemiBold.ttf"
    "${RELOADED_FONT_DIR}/Baloo2-Medium.ttf")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(RecoveredMidiCore PUBLIC -fno-fast-math -ffp-contract=off)
    target_compile_options(RecoveredMidiParameters PUBLIC -fno-fast-math -ffp-contract=off)
endif()

set(RELOADED_APP_PLIST "<key>CFBundleDevelopmentRegion</key><string>en</string><key>CFBundleLocalizations</key><array><string>en</string><string>pt</string></array>")
if(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
    string(APPEND RELOADED_APP_PLIST "<key>LSMinimumSystemVersion</key><string>${CMAKE_OSX_DEPLOYMENT_TARGET}</string>")
endif()
juce_add_gui_app(ReloadedStandalone PRODUCT_NAME "Reloaded Standalone"
    ICON_BIG "${RELOADED_ICON_FILE}"
    BUNDLE_ID local.reloaded.standalone-reconstruction
    PLIST_TO_MERGE "<plist><dict>${RELOADED_APP_PLIST}</dict></plist>"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Use the selected audio input to process your instrument.")
target_sources(ReloadedStandalone PRIVATE app/Main.cpp)
if(APPLE)
    enable_language(OBJCXX)
    find_library(RELOADED_AVFOUNDATION AVFoundation REQUIRED)
    target_sources(ReloadedStandalone PRIVATE app/MacMicrophonePermission.mm)
    target_link_libraries(ReloadedStandalone PRIVATE "${RELOADED_AVFOUNDATION}")
endif()
option(RELOADED_UI_SMOKE_FLOWS "Build isolated internal UI flow checks" OFF)
if(RELOADED_UI_SMOKE_FLOWS)
    target_compile_definitions(ReloadedStandalone PRIVATE RELOADED_UI_SMOKE_FLOWS=1)
endif()
set(RELOADED_RUNTIME_ROOT "${RECONSTRUCTION_ROOT}" CACHE PATH "Checkout for legacy session migration and fallback resources")
target_compile_definitions(ReloadedStandalone PRIVATE
    STANDALONE_SOURCE_ROOT="${RELOADED_RUNTIME_ROOT}"
    RELOADED_APP_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=0 JUCE_PLUGINHOST_AU=0 JUCE_PLUGINHOST_VST=0)
target_link_libraries(ReloadedStandalone PRIVATE RecoveredDsp NativeMidiHost ReloadedInterfaceAssets juce::juce_audio_utils
    juce::juce_recommended_config_flags)

# Device-free rendering of qualified inner cores. This is a separate research
# utility; it does not claim the original host/resampler or a complete preset.
juce_add_console_app(RecoveredOfflineRender PRODUCT_NAME "Recovered Offline Render")
target_sources(RecoveredOfflineRender PRIVATE app/OfflineRender.cpp)
target_compile_definitions(RecoveredOfflineRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RecoveredOfflineRender PRIVATE RecoveredDsp juce::juce_audio_formats juce::juce_data_structures
    juce::juce_recommended_config_flags)

# The app uses declarative parameter bindings and the Reloaded presentation.
set(RELOADED_MATERIALS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/reloaded-materials")
set(RELOADED_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/reconstruction")
set(RELOADED_MODEL_DIR "${RELOADED_RESOURCE_DIR}/models")
set(RELOADED_PRESET_DIR "${RELOADED_RESOURCE_DIR}/presets")
set(RELOADED_LAYOUT_SOURCE "${RELOADED_RESOURCE_DIR}/assets")
file(GLOB_RECURSE RELOADED_BUNDLED_XML CONFIGURE_DEPENDS
    "${RELOADED_MODEL_DIR}/*.xml" "${RELOADED_PRESET_DIR}/*.xml")
set(RELOADED_LAYOUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/reloaded-interface-layouts")
set(RELOADED_LAYOUT_FILES "")
foreach(layout IN ITEMS topBarView topBarViewController
    leftCabPanelView leftCabPanelViewController rightCabPanelView rightCabPanelViewController
    leftMicView leftMicViewController rightMicView rightMicViewController)
    set(target "${RELOADED_LAYOUT_DIR}/${layout}.xml")
    configure_file("${RELOADED_LAYOUT_SOURCE}/${layout}.xml" "${target}" COPYONLY)
    list(APPEND RELOADED_LAYOUT_FILES "${target}")
endforeach()

if(APPLE)
    set(RELOADED_MAC_LOCALIZATION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/localization/mac")
    set(RELOADED_FONT_LICENSES
        "${RELOADED_FONT_DIR}/IBM-Plex-OFL.txt"
        "${RELOADED_FONT_DIR}/Montserrat-OFL.txt"
        "${RELOADED_FONT_DIR}/Baloo-2-OFL.txt")
    set_property(TARGET ReloadedStandalone APPEND PROPERTY LINK_DEPENDS
        "${RELOADED_MATERIALS_DIR}/satin-aluminium-v1.png"
        "${RELOADED_MATERIALS_DIR}/cabinet-materials-v1.png"
        "${RELOADED_MATERIALS_DIR}/rotary-machined-v1.png"
        "${RELOADED_MATERIALS_DIR}/speaker-cone-v1.png"
        "${RELOADED_MATERIALS_DIR}/cab-microphone-v1.png"
        "${RELOADED_MAC_LOCALIZATION_DIR}/en.lproj/InfoPlist.strings"
        "${RELOADED_MAC_LOCALIZATION_DIR}/pt.lproj/InfoPlist.strings"
        ${RELOADED_BUNDLED_XML} ${RELOADED_LAYOUT_FILES} ${RELOADED_FONT_LICENSES})
    add_custom_command(TARGET ReloadedStandalone POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E rm -rf
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${RELOADED_MODEL_DIR}"
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction/models"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${RELOADED_PRESET_DIR}"
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction/presets"
        COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction/assets"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            ${RELOADED_LAYOUT_FILES}
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction/assets"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${RELOADED_MATERIALS_DIR}"
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/reconstruction/assets/reloaded-materials"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${RELOADED_MAC_LOCALIZATION_DIR}"
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/FontLicenses"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${RELOADED_FONT_LICENSES}
            "$<TARGET_BUNDLE_DIR:ReloadedStandalone>/Contents/Resources/FontLicenses"
        COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:ReloadedStandalone>"
        VERBATIM)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app/ProductViewTests.cpp")
    juce_add_console_app(RecoveredProductViewTests PRODUCT_NAME "Recovered Product View Tests")
    target_sources(RecoveredProductViewTests PRIVATE app/ProductViewTests.cpp)
    target_compile_definitions(RecoveredProductViewTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        RELOADED_MATERIALS_SOURCE_DIR="${RELOADED_MATERIALS_DIR}")
    target_link_libraries(RecoveredProductViewTests PRIVATE RecoveredDsp ReloadedInterfaceAssets juce::juce_gui_basics juce::juce_data_structures
        juce::juce_recommended_config_flags)
    add_test(NAME recovered-product-view COMMAND RecoveredProductViewTests
        "${RELOADED_MODEL_DIR}"
        "${RELOADED_LAYOUT_DIR}"
        "${RELOADED_PRESET_DIR}/Default.xml"
        "${CMAKE_BINARY_DIR}/product-view-evidence")
endif()

juce_add_console_app(NativeProductSurfaceTests PRODUCT_NAME "Native Product Surface Tests")
target_sources(NativeProductSurfaceTests PRIVATE app/ProductSurfaceTests.cpp)
target_compile_definitions(NativeProductSurfaceTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
    RELOADED_MATERIALS_SOURCE_DIR="${RELOADED_MATERIALS_DIR}")
target_link_libraries(NativeProductSurfaceTests PRIVATE RecoveredDsp ReloadedInterfaceAssets juce::juce_gui_basics juce::juce_data_structures
    juce::juce_recommended_config_flags)
add_test(NAME native-product-surface COMMAND NativeProductSurfaceTests
    "${RELOADED_MODEL_DIR}"
    "${RELOADED_LAYOUT_DIR}"
    "${RELOADED_PRESET_DIR}/Default.xml"
    "${CMAKE_BINARY_DIR}/product-surface-evidence")

enable_testing()
find_program(RECONSTRUCTION_PYTHON NAMES python3 python REQUIRED)
add_test(NAME recovered-offline-render COMMAND "${RECONSTRUCTION_PYTHON}"
    "${CMAKE_CURRENT_SOURCE_DIR}/app/verify_offline_render.py"
    "$<TARGET_FILE:RecoveredOfflineRender>" "${CMAKE_BINARY_DIR}/offline-evidence"
    "${RELOADED_PRESET_DIR}/Default.xml")
add_executable(RecoveredDspTests dsp/RecoveredDspTests.cpp)
target_link_libraries(RecoveredDspTests PRIVATE RecoveredDsp)
add_test(NAME recovered-dsp-arithmetic COMMAND RecoveredDspTests)

add_executable(RecoveredAmpTests dsp/amps/RecoveredAmpTests.cpp)
target_link_libraries(RecoveredAmpTests PRIVATE RecoveredDsp)
add_test(NAME recovered-d30-mono COMMAND RecoveredAmpTests)

add_executable(RecoveredStarTests dsp/amps/RecoveredStarTests.cpp)
target_link_libraries(RecoveredStarTests PRIVATE RecoveredDsp)
add_test(NAME recovered-star-mono COMMAND RecoveredStarTests)

add_executable(RecoveredLeadStageTests dsp/amps/RecoveredLeadStageTests.cpp)
target_link_libraries(RecoveredLeadStageTests PRIVATE RecoveredDsp)
add_test(NAME recovered-lead-stages COMMAND RecoveredLeadStageTests)

add_executable(RecoveredLeadMonoTests dsp/amps/RecoveredLeadMonoTests.cpp)
target_link_libraries(RecoveredLeadMonoTests PRIVATE RecoveredDsp)
add_test(NAME recovered-vishnu-mono COMMAND RecoveredLeadMonoTests)

add_executable(RecoveredAmpComboTests dsp/amps/RecoveredAmpComboTests.cpp)
target_link_libraries(RecoveredAmpComboTests PRIVATE RecoveredDsp)
add_test(NAME recovered-amp-selector COMMAND RecoveredAmpComboTests)

add_executable(RecoveredParameterMappingTests dsp/amps/RecoveredParameterMappingTests.cpp)
target_link_libraries(RecoveredParameterMappingTests PRIVATE RecoveredDsp)
add_test(NAME recovered-parameter-mapping COMMAND RecoveredParameterMappingTests)

if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    enable_language(ASM)
    target_sources(RecoveredDsp PRIVATE dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacResampling.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/RecoveredMacStereoGain.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacGainOwner.cpp
        dsp/amps/mac/RecoveredMacFloatParameterMapping.cpp
        dsp/amps/mac/RecoveredMacStarActive.cpp dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedMixedAmp.cpp
        dsp/amps/mac/RecoveredPreparedMixedAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedMixedAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedMixedAmpPairControl.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpPairControl.cpp
        dsp/eq/mac/RecoveredMacEqCore.cpp dsp/eq/mac/RecoveredMacStereoEq.cpp
        dsp/mod/mac/RecoveredMacModWave.cpp
        dsp/mod/mac/RecoveredMacModTremoloMath.cpp
        dsp/mod/mac/RecoveredMacModTremoloControls.cpp
        dsp/mod/mac/RecoveredMacModSlew.cpp
        dsp/mod/mac/RecoveredMacModSlewPreparation.cpp
        dsp/mod/mac/RecoveredMacModWaveModes.cpp
        dsp/mod/mac/RecoveredMacModTremoloMorph.cpp
        dsp/mod/mac/shape0/LocalShape0Math.cpp dsp/mod/mac/shape0/LocalShape0Wave.cpp)
    set_property(SOURCE dsp/mod/mac/RecoveredMacModWave.cpp
        dsp/mod/mac/shape0/LocalShape0Math.cpp dsp/mod/mac/shape0/LocalShape0Wave.cpp
        APPEND PROPERTY COMPILE_OPTIONS -fno-builtin-sinf)
    add_executable(RecoveredMacModAffineMathTests dsp/mod/mac/shape0/LocalShape0MathTests.cpp)
    add_executable(RecoveredMacModWaveMathTests dsp/mod/mac/shape0/LocalShape0WaveTests.cpp)
    add_executable(RecoveredMacModWaveTests dsp/mod/mac/RecoveredMacModWaveTests.cpp)
    foreach(wave_test RecoveredMacModAffineMathTests RecoveredMacModWaveMathTests RecoveredMacModWaveTests)
        target_link_libraries(${wave_test} PRIVATE RecoveredDsp)
        target_compile_options(${wave_test} PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf)
    endforeach()
    add_test(NAME recovered-mac-mod-affine-math COMMAND RecoveredMacModAffineMathTests)
    add_test(NAME recovered-mac-mod-wave-math COMMAND RecoveredMacModWaveMathTests)
    add_test(NAME recovered-mac-mod-wave COMMAND RecoveredMacModWaveTests)
    add_executable(RecoveredMacModTremoloTests dsp/mod/mac/RecoveredMacModTremoloTests.cpp)
    target_link_libraries(RecoveredMacModTremoloTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModTremoloTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf)
    add_test(NAME recovered-mac-mod-tremolo COMMAND RecoveredMacModTremoloTests)
    add_executable(RecoveredMacModTremoloControlsTests dsp/mod/mac/RecoveredMacModTremoloControlsTests.cpp)
    target_link_libraries(RecoveredMacModTremoloControlsTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModTremoloControlsTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf)
    add_test(NAME recovered-mac-mod-tremolo-controls COMMAND RecoveredMacModTremoloControlsTests)
    add_executable(RecoveredMacModTremoloClockTests dsp/mod/mac/RecoveredMacModTremoloClockTests.cpp)
    target_link_libraries(RecoveredMacModTremoloClockTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModTremoloClockTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf)
    add_test(NAME recovered-mac-mod-tremolo-clock COMMAND RecoveredMacModTremoloClockTests)
    add_executable(RecoveredMacModSlewTests dsp/mod/mac/RecoveredMacModSlewTests.cpp)
    target_link_libraries(RecoveredMacModSlewTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModSlewTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf)
    add_test(NAME recovered-mac-mod-slew COMMAND RecoveredMacModSlewTests)

    add_executable(RecoveredMacModSlewPreparationTests dsp/mod/mac/RecoveredMacModSlewPreparationTests.cpp)
    target_link_libraries(RecoveredMacModSlewPreparationTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModSlewPreparationTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-powf)
    add_test(NAME recovered-mac-mod-slew-preparation COMMAND RecoveredMacModSlewPreparationTests)

    add_executable(RecoveredMacModWaveModesTests dsp/mod/mac/RecoveredMacModWaveModesTests.cpp)
    target_link_libraries(RecoveredMacModWaveModesTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModWaveModesTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-sinf -fno-builtin-powf)
    add_test(NAME recovered-mac-mod-wave-modes COMMAND RecoveredMacModWaveModesTests)

    add_executable(RecoveredMacModTremoloMorphTests dsp/mod/mac/RecoveredMacModTremoloMorphTests.cpp)
    target_link_libraries(RecoveredMacModTremoloMorphTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredMacModTremoloMorphTests PRIVATE -fno-fast-math -ffp-contract=off -fno-builtin-exp2f -fno-builtin-powf -fno-builtin-sinf)
    add_test(NAME recovered-mac-mod-tremolo-morph COMMAND RecoveredMacModTremoloMorphTests)
    # Keep the reviewed normal libSystem tanhf dependency explicit.
    set_property(SOURCE dsp/amps/mac/RecoveredMacStarCore.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-builtin-tanhf)
    set_property(SOURCE dsp/amps/mac/RecoveredPreparedMixedAmp.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-builtin-tanhf)
    set_property(SOURCE dsp/amps/mac/RecoveredPreparedMixedAmpLifecycle.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-builtin-tanhf)
    set_property(SOURCE dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/NativeSignalPath.cpp APPEND PROPERTY COMPILE_OPTIONS -fno-builtin-tanhf)
    add_executable(RecoveredMacParameterTargetTests dsp/RecoveredMacParameterTargetTests.cpp)
    target_link_libraries(RecoveredMacParameterTargetTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-parameter-target COMMAND RecoveredMacParameterTargetTests
        "${CMAKE_BINARY_DIR}/mac-parameter-target-tests.json")
    add_executable(RecoveredMacStarCoreTests dsp/amps/mac/RecoveredMacStarCoreTests.cpp)
    target_link_libraries(RecoveredMacStarCoreTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-core COMMAND RecoveredMacStarCoreTests)
    add_executable(RecoveredMacStarControlMappingTests dsp/amps/mac/RecoveredMacStarControlMappingTests.cpp)
    target_link_libraries(RecoveredMacStarControlMappingTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-control-mapping COMMAND RecoveredMacStarControlMappingTests)
    add_executable(NativeMacEqIntegrationTests dsp/NativeMacEqIntegrationTests.cpp)
    target_link_libraries(NativeMacEqIntegrationTests PRIVATE RecoveredDsp)
    add_test(NAME native-mac-eq-integration COMMAND NativeMacEqIntegrationTests)
    add_executable(RecoveredMacEqTests dsp/eq/mac/RecoveredMacEqTests.cpp)
    target_link_libraries(RecoveredMacEqTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-eq COMMAND RecoveredMacEqTests)
    add_executable(RecoveredMacEqGoldenTests dsp/eq/mac/RecoveredMacEqGoldenTests.cpp)
    target_link_libraries(RecoveredMacEqGoldenTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-eq-golden COMMAND RecoveredMacEqGoldenTests)
    add_executable(RecoveredMacEqCompositionTests dsp/eq/mac/RecoveredMacEqCompositionTests.cpp)
    target_link_libraries(RecoveredMacEqCompositionTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-eq-composition COMMAND RecoveredMacEqCompositionTests)
    add_executable(RecoveredMacStarParameterTests dsp/amps/mac/RecoveredMacStarParameterTests.cpp)
    target_link_libraries(RecoveredMacStarParameterTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-parameter COMMAND RecoveredMacStarParameterTests)
    add_executable(RecoveredMacResamplingTests dsp/amps/mac/RecoveredMacResamplingTests.cpp
        dsp/amps/mac/OwnedMacResamplingArithmetic.S)
    target_link_libraries(RecoveredMacResamplingTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-resampling COMMAND RecoveredMacResamplingTests)
    add_executable(RecoveredMacMonoGainTests dsp/amps/mac/RecoveredMacMonoGainTests.cpp)
    target_link_libraries(RecoveredMacMonoGainTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-mono-gain COMMAND RecoveredMacMonoGainTests)
    add_executable(RecoveredMacStereoGainTests dsp/amps/mac/RecoveredMacStereoGainTests.cpp)
    target_link_libraries(RecoveredMacStereoGainTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-stereo-gain COMMAND RecoveredMacStereoGainTests)
    add_executable(RecoveredMacMonoGainRetainedTests dsp/amps/mac/RecoveredMacMonoGainRetainedTests.cpp)
    target_link_libraries(RecoveredMacMonoGainRetainedTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-mono-gain-retained COMMAND RecoveredMacMonoGainRetainedTests)
    add_executable(RecoveredMacGainControlsTests dsp/amps/mac/RecoveredMacGainControlsTests.cpp
        dsp/amps/mac/OwnedMacGainControlArithmetic.S)
    target_link_libraries(RecoveredMacGainControlsTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-gain-controls COMMAND RecoveredMacGainControlsTests)
    add_executable(RecoveredMacGainControlsRetainedTests dsp/amps/mac/RecoveredMacGainControlsRetainedTests.cpp)
    target_link_libraries(RecoveredMacGainControlsRetainedTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-gain-controls-retained COMMAND RecoveredMacGainControlsRetainedTests)
    add_executable(RecoveredMacGainOwnerTests dsp/amps/mac/RecoveredMacGainOwnerTests.cpp)
    target_link_libraries(RecoveredMacGainOwnerTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-gain-owner COMMAND RecoveredMacGainOwnerTests)
    add_executable(RecoveredMacFloatParameterMappingTests dsp/amps/mac/RecoveredMacFloatParameterMappingTests.cpp
        dsp/amps/mac/OwnedMacFloatParameterMapping.S)
    target_link_libraries(RecoveredMacFloatParameterMappingTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-float-parameter-mapping COMMAND RecoveredMacFloatParameterMappingTests)
    add_executable(RecoveredMacStarActiveTests dsp/amps/mac/RecoveredMacStarActiveTests.cpp)
    target_link_libraries(RecoveredMacStarActiveTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-active COMMAND RecoveredMacStarActiveTests)
    add_executable(RecoveredMacAmpRoutingTests dsp/amps/mac/RecoveredMacAmpRoutingTests.cpp)
    target_link_libraries(RecoveredMacAmpRoutingTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-amp-routing COMMAND RecoveredMacAmpRoutingTests)
    add_executable(RecoveredMacAmpRoutingObservedTests dsp/amps/mac/RecoveredMacAmpRoutingObservedTests.cpp)
    target_link_libraries(RecoveredMacAmpRoutingObservedTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-amp-routing-observed COMMAND RecoveredMacAmpRoutingObservedTests)
    add_executable(RecoveredMacAmpRoutingLifecycleTests dsp/amps/mac/RecoveredMacAmpRoutingLifecycleTests.cpp)
    target_link_libraries(RecoveredMacAmpRoutingLifecycleTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-amp-routing-lifecycle COMMAND RecoveredMacAmpRoutingLifecycleTests)
    add_executable(RecoveredMacStarOwnerTests dsp/amps/mac/RecoveredMacStarOwnerTests.cpp)
    target_link_libraries(RecoveredMacStarOwnerTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-owner COMMAND RecoveredMacStarOwnerTests)
    add_executable(RecoveredMacStarLifecycleTests dsp/amps/mac/RecoveredMacStarLifecycleTests.cpp)
    target_link_libraries(RecoveredMacStarLifecycleTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-star-lifecycle COMMAND RecoveredMacStarLifecycleTests)
    add_executable(RecoveredMacMasterRetainedTests dsp/amps/mac/RecoveredMacMasterRetainedTests.cpp)
    target_link_libraries(RecoveredMacMasterRetainedTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-master-retained COMMAND RecoveredMacMasterRetainedTests)
    add_executable(RecoveredPreparedMixedAmpTests dsp/amps/mac/RecoveredPreparedMixedAmpTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpTests PRIVATE RecoveredDsp)
    target_link_options(RecoveredPreparedMixedAmpTests PRIVATE "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-mixed-real-link.map")
    add_test(NAME recovered-prepared-mixed-amp COMMAND RecoveredPreparedMixedAmpTests)
    add_executable(RecoveredPreparedMixedAmpLifecycleTests dsp/amps/mac/RecoveredPreparedMixedAmpLifecycleTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpLifecycleTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-prepared-mixed-amp-lifecycle COMMAND RecoveredPreparedMixedAmpLifecycleTests)
    add_executable(RecoveredPreparedMixedAmpPairControlTests dsp/amps/mac/RecoveredPreparedMixedAmpPairControlTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpPairControlTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedMixedAmpPairControlTests PRIVATE -fno-builtin-tanhf)
    target_link_options(RecoveredPreparedMixedAmpPairControlTests PRIVATE "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-mixed-pair-control-real-link.map")
    add_test(NAME recovered-prepared-mixed-amp-pair-control COMMAND RecoveredPreparedMixedAmpPairControlTests)
    add_executable(RecoveredPreparedMixedAmpStereoTests dsp/amps/mac/RecoveredPreparedMixedAmpStereoTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpStereoTests PRIVATE RecoveredDsp)
    target_link_options(RecoveredPreparedMixedAmpStereoTests PRIVATE "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-mixed-stereo-real-link.map")
    add_test(NAME recovered-prepared-mixed-amp-stereo COMMAND RecoveredPreparedMixedAmpStereoTests)
    add_executable(RecoveredPreparedMixedAmpStereoFalseTests dsp/amps/mac/RecoveredPreparedMixedAmpStereoFalseTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpStereoFalseTests PRIVATE RecoveredDsp)
    target_link_options(RecoveredPreparedMixedAmpStereoFalseTests PRIVATE "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-mixed-stereo-false-link.map")
    add_test(NAME recovered-prepared-mixed-amp-stereo-false COMMAND RecoveredPreparedMixedAmpStereoFalseTests)
    # The test object supplies its own Active symbol before the static archive.
    # The link-map qualification verifies the real Active object is not extracted.
    add_executable(RecoveredPreparedMixedAmpStarFalseTests dsp/amps/mac/RecoveredPreparedMixedAmpStarFalseTests.cpp)
    target_link_libraries(RecoveredPreparedMixedAmpStarFalseTests PRIVATE RecoveredDsp)
    target_link_options(RecoveredPreparedMixedAmpStarFalseTests PRIVATE "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-mixed-star-false-link.map")
    add_test(NAME recovered-prepared-mixed-amp-star-false COMMAND RecoveredPreparedMixedAmpStarFalseTests)
endif()

add_executable(RecoveredAmpResamplingTests dsp/amps/RecoveredAmpResamplingTests.cpp)
target_link_libraries(RecoveredAmpResamplingTests PRIVATE RecoveredDsp)
add_test(NAME recovered-engine-resampling COMMAND RecoveredAmpResamplingTests)

add_executable(RecoveredAmpAutomationTests dsp/amps/RecoveredAmpAutomationTests.cpp)
target_link_libraries(RecoveredAmpAutomationTests PRIVATE RecoveredDsp)
add_test(NAME recovered-amp-automation COMMAND RecoveredAmpAutomationTests)

add_executable(NativeAudioAdapterTests dsp/NativeAudioAdapterTests.cpp)
target_link_libraries(NativeAudioAdapterTests PRIVATE RecoveredDsp)
add_test(NAME native-host-stream COMMAND NativeAudioAdapterTests "${CMAKE_BINARY_DIR}/native-host-test-results.json")

add_executable(RecoveredStereoEqTests dsp/eq/StereoEqTests.cpp)
target_link_libraries(RecoveredStereoEqTests PRIVATE RecoveredDsp)
add_test(NAME recovered-stereo-eq COMMAND RecoveredStereoEqTests
    "${CMAKE_CURRENT_SOURCE_DIR}/dsp/eq/fixtures/input.bin"
    "${CMAKE_CURRENT_SOURCE_DIR}/dsp/eq/fixtures/reference.bin" "${CMAKE_BINARY_DIR}/stereo-eq-test-results.json")

add_executable(RecoveredEqLifecycleTests dsp/eq/RecoveredEqLifecycleTests.cpp)
target_link_libraries(RecoveredEqLifecycleTests PRIVATE RecoveredDsp)
add_test(NAME recovered-eq-lifecycle COMMAND RecoveredEqLifecycleTests)

add_executable(RecoveredModInitialSelectionTests dsp/mod/RecoveredModInitialSelectionTests.cpp)
target_link_libraries(RecoveredModInitialSelectionTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mod-initial-selection COMMAND RecoveredModInitialSelectionTests)

add_executable(RecoveredStockCabTests dsp/cab/CabStockTests.cpp)
target_link_libraries(RecoveredStockCabTests PRIVATE RecoveredDsp)
add_test(NAME recovered-stock-cabinets COMMAND RecoveredStockCabTests)

add_executable(RecoveredCabRoomTests dsp/cab/CabRoomTests.cpp)
target_link_libraries(RecoveredCabRoomTests PRIVATE RecoveredDsp)
add_test(NAME recovered-cabinet-room COMMAND RecoveredCabRoomTests)

add_executable(RecoveredCustomCabTests dsp/cab/CustomCabTests.cpp)
target_link_libraries(RecoveredCustomCabTests PRIVATE RecoveredDsp)
add_test(NAME recovered-custom-cabinet COMMAND RecoveredCustomCabTests)

juce_add_console_app(NativeIRCacheTests PRODUCT_NAME "Native IR Cache Tests")
target_sources(NativeIRCacheTests PRIVATE app/NativeIRCacheTests.cpp)
target_compile_definitions(NativeIRCacheTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(NativeIRCacheTests PRIVATE RecoveredDsp juce::juce_audio_formats
    juce::juce_gui_basics juce::juce_data_structures juce::juce_recommended_config_flags)
add_test(NAME native-custom-ir-files COMMAND NativeIRCacheTests "${RELOADED_RESOURCE_DIR}" "${CMAKE_BINARY_DIR}/ir-cache-evidence")

add_executable(RecoveredDrive1981Tests dsp/drives/Drive1981Tests.cpp)
target_link_libraries(RecoveredDrive1981Tests PRIVATE RecoveredDsp)
add_test(NAME recovered-1981-mono COMMAND RecoveredDrive1981Tests)

add_executable(RecoveredProteinTests dsp/drives/ProteinTests.cpp)
target_link_libraries(RecoveredProteinTests PRIVATE RecoveredDsp)
add_test(NAME recovered-protein-mono COMMAND RecoveredProteinTests)

add_executable(RecoveredCompTests dsp/compressor/RecoveredCompTests.cpp)
target_link_libraries(RecoveredCompTests PRIVATE RecoveredDsp)
add_test(NAME recovered-compressor-neural COMMAND RecoveredCompTests)

add_executable(RecoveredCompMonoTests dsp/compressor/RecoveredCompMonoTests.cpp)
target_link_libraries(RecoveredCompMonoTests PRIVATE RecoveredDsp)
add_test(NAME recovered-compressor-mono COMMAND RecoveredCompMonoTests)

add_executable(RecoveredInputGateTests dsp/gate/InputGateTests.cpp)
target_link_libraries(RecoveredInputGateTests PRIVATE RecoveredDsp)
add_test(NAME recovered-input-gate COMMAND RecoveredInputGateTests)

add_executable(RecoveredTunerTests dsp/tuner/RecoveredTunerTests.cpp)
target_link_libraries(RecoveredTunerTests PRIVATE RecoveredDsp)
add_test(NAME recovered-tuner COMMAND RecoveredTunerTests)

add_executable(RecoveredMetronomeTests dsp/metronome/MetronomeTests.cpp)
target_link_libraries(RecoveredMetronomeTests PRIVATE RecoveredDsp)
add_test(NAME recovered-metronome COMMAND RecoveredMetronomeTests)

add_executable(RecoveredGuiTapTests dsp/timefx/tape/tap/TestRecoveredGuiTap.cpp)
target_link_libraries(RecoveredGuiTapTests PRIVATE RecoveredDsp)
add_test(NAME recovered-gui-tap COMMAND RecoveredGuiTapTests)

add_executable(RecoveredMidiCoreTests app/midi/core/RecoveredMidiCoreTests.cpp)
target_link_libraries(RecoveredMidiCoreTests PRIVATE RecoveredMidiCore)
add_test(NAME recovered-midi-dispatch COMMAND RecoveredMidiCoreTests)

add_executable(RecoveredMidiLearnTests app/midi/learn/RecoveredMidiLearnTests.cpp)
target_link_libraries(RecoveredMidiLearnTests PRIVATE RecoveredMidiCore)
add_test(NAME recovered-midi-learn COMMAND RecoveredMidiLearnTests)

add_executable(RecoveredMidiParametersTests app/midi/parameters/RecoveredMidiParametersTests.cpp)
target_link_libraries(RecoveredMidiParametersTests PRIVATE RecoveredMidiParameters)
add_test(NAME recovered-midi-parameters COMMAND RecoveredMidiParametersTests)

juce_add_console_app(RecoveredMidiStorageTests PRODUCT_NAME "Recovered MIDI Storage Tests")
target_sources(RecoveredMidiStorageTests PRIVATE app/midi/storage/TestRecoveredMidiMap.cpp)
target_link_libraries(RecoveredMidiStorageTests PRIVATE RecoveredMidiStorage juce::juce_data_structures juce::juce_recommended_config_flags)
add_test(NAME recovered-midi-storage COMMAND RecoveredMidiStorageTests "${RECONSTRUCTION_ROOT}" "${CMAKE_BINARY_DIR}/midi-storage-test-results.json")

juce_add_console_app(NativeMidiHostTests PRODUCT_NAME "Native MIDI Host Tests")
target_sources(NativeMidiHostTests PRIVATE app/MidiHostEngineTests.cpp)
target_link_libraries(NativeMidiHostTests PRIVATE RecoveredMidiStorage juce::juce_data_structures juce::juce_recommended_config_flags)
add_test(NAME native-midi-model-session COMMAND NativeMidiHostTests "${RECONSTRUCTION_ROOT}" "${CMAKE_BINARY_DIR}/midi-host-test-results.json")

juce_add_console_app(NativeMidiPresetLibraryTests PRODUCT_NAME "Native MIDI Preset Library Tests")
target_sources(NativeMidiPresetLibraryTests PRIVATE app/midi/host/NativeMidiPresetLibraryTests.cpp)
target_link_libraries(NativeMidiPresetLibraryTests PRIVATE NativeMidiHost juce::juce_recommended_config_flags)
add_test(NAME native-midi-preset-library COMMAND NativeMidiPresetLibraryTests "${CMAKE_BINARY_DIR}/midi-preset-library-evidence" "${CMAKE_BINARY_DIR}/midi-preset-library-evidence/report.json")

juce_add_console_app(NativeMidiControllerTests PRODUCT_NAME "Native MIDI Controller Tests")
target_sources(NativeMidiControllerTests PRIVATE app/NativeMidiControllerTests.cpp)
target_link_libraries(NativeMidiControllerTests PRIVATE NativeMidiHost juce::juce_recommended_config_flags)
add_test(NAME native-midi-controller COMMAND NativeMidiControllerTests "${RELOADED_RESOURCE_DIR}" "${CMAKE_BINARY_DIR}/midi-controller-evidence")

juce_add_console_app(MidiMappingsPanelTests PRODUCT_NAME "MIDI Mappings Panel Tests")
target_sources(MidiMappingsPanelTests PRIVATE app/MidiMappingsPanelTests.cpp)
target_compile_definitions(MidiMappingsPanelTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(MidiMappingsPanelTests PRIVATE NativeMidiHost ReloadedInterfaceAssets juce::juce_gui_basics juce::juce_recommended_config_flags)
add_test(NAME native-midi-editor COMMAND MidiMappingsPanelTests "${CMAKE_BINARY_DIR}/midi-panel-evidence")
add_test(NAME native-midi-queued-learn COMMAND MidiMappingsPanelTests --queued-learn
    "${RELOADED_RESOURCE_DIR}" "${CMAKE_BINARY_DIR}/midi-panel-evidence/queued-learn.json")
add_test(NAME native-midi-mapping-edits COMMAND MidiMappingsPanelTests --mapping-edits
    "${RELOADED_RESOURCE_DIR}" "${CMAKE_BINARY_DIR}/midi-panel-evidence/mapping-edits.json")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    juce_add_console_app(NativeMidiControllerSanitizerTests PRODUCT_NAME "Native MIDI Controller Sanitizer Tests")
    target_sources(NativeMidiControllerSanitizerTests PRIVATE app/NativeMidiControllerTests.cpp)
    target_link_libraries(NativeMidiControllerSanitizerTests PRIVATE NativeMidiHost juce::juce_recommended_config_flags)
    target_compile_options(NativeMidiControllerSanitizerTests PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(NativeMidiControllerSanitizerTests PRIVATE -fsanitize=address,undefined)
    add_test(NAME native-midi-controller-sanitizers COMMAND NativeMidiControllerSanitizerTests "${RECONSTRUCTION_ROOT}" "${CMAKE_BINARY_DIR}/midi-controller-sanitizer-evidence")
endif()

add_executable(RecoveredModMonoTests dsp/mod/RecoveredModMonoTests.cpp)
target_link_libraries(RecoveredModMonoTests PRIVATE RecoveredDsp)
add_test(NAME recovered-modulation-mono COMMAND RecoveredModMonoTests)

add_executable(RecoveredModClockTests dsp/mod/RecoveredModClockTests.cpp)
target_link_libraries(RecoveredModClockTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mod-clock COMMAND RecoveredModClockTests)

add_executable(RecoveredMacModClockTests dsp/mod/mac/RecoveredMacModClockTests.cpp)
target_link_libraries(RecoveredMacModClockTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mac-mod-clock COMMAND RecoveredMacModClockTests)

add_executable(RecoveredMacModClockContextTests dsp/mod/mac/RecoveredMacModClockContextTests.cpp)
target_link_libraries(RecoveredMacModClockContextTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mac-mod-clock-context COMMAND RecoveredMacModClockContextTests)

add_executable(RecoveredMacModChorusControlTests dsp/mod/mac/RecoveredMacModChorusControlTests.cpp)
target_link_libraries(RecoveredMacModChorusControlTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mac-mod-chorus-control COMMAND RecoveredMacModChorusControlTests)

add_executable(RecoveredMacModMeterTests dsp/mod/mac/RecoveredMacModMeterTests.cpp)
target_link_libraries(RecoveredMacModMeterTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mac-mod-meter COMMAND RecoveredMacModMeterTests)

add_executable(RecoveredMacModChorusAudioTests dsp/mod/mac/RecoveredMacModChorusAudioTests.cpp)
target_link_libraries(RecoveredMacModChorusAudioTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mac-mod-chorus-audio COMMAND RecoveredMacModChorusAudioTests)

if(APPLE)
    add_executable(RecoveredMacModChorusPreparationTests dsp/mod/mac/RecoveredMacModChorusPreparationTests.cpp)
    target_link_libraries(RecoveredMacModChorusPreparationTests PRIVATE RecoveredDsp)
    add_test(NAME recovered-mac-mod-chorus-preparation COMMAND RecoveredMacModChorusPreparationTests)
endif()

add_executable(RecoveredModClockedTests dsp/mod/RecoveredModClockedTests.cpp)
target_link_libraries(RecoveredModClockedTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mod-clocked COMMAND RecoveredModClockedTests)

add_executable(RecoveredModChorusLifecycleTests dsp/mod/RecoveredModChorusLifecycleTests.cpp)
target_link_libraries(RecoveredModChorusLifecycleTests PRIVATE RecoveredDsp)
add_test(NAME recovered-mod-chorus-lifecycle COMMAND RecoveredModChorusLifecycleTests)

add_executable(NativeModulationContextTests dsp/NativeModulationContextTests.cpp)
target_link_libraries(NativeModulationContextTests PRIVATE RecoveredDsp)
add_test(NAME native-modulation-context COMMAND NativeModulationContextTests)

add_executable(RecoveredTransposeTests dsp/transpose/TransposeTests.cpp)
target_link_libraries(RecoveredTransposeTests PRIVATE RecoveredDsp)
add_test(NAME recovered-transpose-mono-stereo COMMAND RecoveredTransposeTests)

add_executable(RecoveredTapeRealtimeTests dsp/timefx/tape/complete/TapeRealtimeReference.cpp)
target_link_libraries(RecoveredTapeRealtimeTests PRIVATE RecoveredDsp)
add_test(NAME recovered-tape-realtime COMMAND RecoveredTapeRealtimeTests)

add_executable(RecoveredTapeLifecycleTests dsp/timefx/tape/RecoveredTapeLifecycleTests.cpp)
target_link_libraries(RecoveredTapeLifecycleTests PRIVATE RecoveredDsp)
add_test(NAME recovered-tape-lifecycle COMMAND RecoveredTapeLifecycleTests)

add_executable(RecoveredTapePublicLifecycleTests dsp/timefx/tape/RecoveredTapePublicLifecycleTests.cpp)
target_link_libraries(RecoveredTapePublicLifecycleTests PRIVATE RecoveredDsp)
add_test(NAME recovered-tape-public-lifecycle COMMAND RecoveredTapePublicLifecycleTests)

add_executable(RecoveredReverbRealtimeTests dsp/timefx/late/ReverbRealtimeReference.cpp)
target_link_libraries(RecoveredReverbRealtimeTests PRIVATE RecoveredDsp)
add_test(NAME recovered-reverb-realtime COMMAND RecoveredReverbRealtimeTests)

add_executable(RecoveredDoublerRuntimeTests dsp/doubler/DoublerRuntimeReference.cpp)
target_link_libraries(RecoveredDoublerRuntimeTests PRIVATE RecoveredDsp)
add_test(NAME recovered-doubler-realtime COMMAND RecoveredDoublerRuntimeTests)

juce_add_console_app(RecoveredStateTests PRODUCT_NAME "Recovered State Tests")
target_sources(RecoveredStateTests PRIVATE contracts/StateTests.cpp)
target_compile_definitions(RecoveredStateTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(RecoveredStateTests PRIVATE juce::juce_data_structures juce::juce_recommended_config_flags)
add_test(NAME recovered-state-roundtrip COMMAND RecoveredStateTests
    "${RELOADED_RESOURCE_DIR}" "${CMAKE_BINARY_DIR}/state-test-results.json")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/app/RuntimeTests.cpp")
    juce_add_console_app(StandaloneRuntimeTests PRODUCT_NAME "Standalone Runtime Tests")
    target_sources(StandaloneRuntimeTests PRIVATE app/RuntimeTests.cpp)
    target_compile_definitions(StandaloneRuntimeTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        RELOADED_TEST_MODEL_DIR="${RELOADED_MODEL_DIR}"
        RELOADED_TEST_PRESET_DIR="${RELOADED_PRESET_DIR}")
    target_link_libraries(StandaloneRuntimeTests PRIVATE RecoveredDsp juce::juce_audio_utils
        juce::juce_recommended_config_flags)
    if(MSVC)
        # This test keeps multiple reference snapshots alive across the callback comparisons.
        target_link_options(StandaloneRuntimeTests PRIVATE /STACK:8388608)
        add_test(NAME standalone-adapter COMMAND "${RECONSTRUCTION_PYTHON}"
            "${CMAKE_CURRENT_SOURCE_DIR}/script/run_native_test.py"
            "$<TARGET_FILE:StandaloneRuntimeTests>" "${CMAKE_BINARY_DIR}/runtime-test-results.json")
    else()
        add_test(NAME standalone-adapter COMMAND StandaloneRuntimeTests "${CMAKE_BINARY_DIR}/runtime-test-results.json")
    endif()
endif()

# Isolated retained-conditioner regression; no Native/runtime selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30ConditionerTests
        dsp/amps/mac/RecoveredMacD30ConditionerTests.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredMacD30ConditionerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30ConditionerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-conditioner COMMAND RecoveredMacD30ConditionerTests)
endif()

# Shared Mac numerical core; D30 wrappers remain in an isolated OWN test.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    target_sources(RecoveredDsp PRIVATE dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp)
    add_executable(RecoveredMacCommonCorePlumbingTests
        dsp/amps/mac/MacCommonCorePlumbingTests.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp)
    target_include_directories(RecoveredMacCommonCorePlumbingTests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/dsp/amps/mac"
        "${CMAKE_CURRENT_SOURCE_DIR}/dsp/amps")
    target_compile_options(RecoveredMacCommonCorePlumbingTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-common-core-plumbing COMMAND RecoveredMacCommonCorePlumbingTests)
endif()

# Retained D30 numerical core/composition data; no Source code or Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30CoreRetainedTests
        dsp/amps/mac/RecoveredMacD30CoreRetainedTests.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredMacD30CoreRetainedTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30CoreRetainedTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-core-retained COMMAND RecoveredMacD30CoreRetainedTests)
endif()

# Prepared D30 active-body composition remains separate from the Native app.
# Existing test indices stay fixed; this new target is registered last.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30ActiveTests
        dsp/amps/mac/RecoveredMacD30ActiveTests.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp)
    target_include_directories(RecoveredMacD30ActiveTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30ActiveTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-active COMMAND RecoveredMacD30ActiveTests)
endif()

# D30 finite-current callback and delivery into the prepared active component.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30MasterCurrentTests
        dsp/amps/mac/RecoveredMacD30MasterCurrentTests.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp)
    target_include_directories(RecoveredMacD30MasterCurrentTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30MasterCurrentTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-master-current COMMAND RecoveredMacD30MasterCurrentTests)
endif()

# Prepared D30 control owner; caller-prepared OWN composition, no Native profile.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30OwnerTests
        dsp/amps/mac/RecoveredMacD30OwnerTests.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/OwnedMacGainControlArithmetic.S)
    target_include_directories(RecoveredMacD30OwnerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30OwnerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-owner COMMAND RecoveredMacD30OwnerTests)
endif()

# Bounded D30 numerical prepare effects; no Source loader or Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30LifecycleTests
        dsp/amps/mac/RecoveredMacD30LifecycleTests.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp)
    target_include_directories(RecoveredMacD30LifecycleTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30LifecycleTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-lifecycle COMMAND RecoveredMacD30LifecycleTests)
endif()

# Model coefficients statically bound to Mac965a; data-only OWN accessor.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30ModelTests
        dsp/amps/mac/RecoveredMacD30ModelTests.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp)
    target_include_directories(RecoveredMacD30ModelTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30ModelTests PRIVATE
        -fno-fast-math -ffp-contract=off -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-d30-model COMMAND RecoveredMacD30ModelTests)
endif()

# Narrow cold numerical owner seed, with explicit prepared-composition checks.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacD30ColdOwnerTests
        dsp/amps/mac/RecoveredMacD30ColdOwnerTests.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp)
    target_include_directories(RecoveredMacD30ColdOwnerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacD30ColdOwnerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-d30-cold-owner COMMAND RecoveredMacD30ColdOwnerTests)
endif()

# Explicit global-public/downstream boundaries; combined owners keep one transaction.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacAmpOwnerPhasesTests
        dsp/amps/mac/RecoveredMacAmpOwnerPhasesTests.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp)
    target_include_directories(RecoveredMacAmpOwnerPhasesTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_options(RecoveredMacAmpOwnerPhasesTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    add_test(NAME recovered-mac-amp-owner-phases COMMAND RecoveredMacAmpOwnerPhasesTests)
endif()

# Prepared D30Mac + StarMac + LeadPE composition, still isolated from Native.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedD30StarAmpTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-d30-star-amp COMMAND RecoveredPreparedD30StarAmpTests)
endif()

# Separate OWN finite-false/corruption glue: never link the two real Active objects.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedD30StarAmpFalseTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpFalseTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpFalseTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpFalseTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpFalseTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    target_link_options(RecoveredPreparedD30StarAmpFalseTests PRIVATE
        "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-d30-star-false-link.map")
    add_test(NAME recovered-prepared-d30-star-amp-false COMMAND RecoveredPreparedD30StarAmpFalseTests)
endif()

# Explicit fresh/warm OWN lifecycle for the new prepared mixed driver.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedD30StarAmpLifecycleTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycleTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpLifecycleTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpLifecycleTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpLifecycleTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-d30-star-amp-lifecycle COMMAND RecoveredPreparedD30StarAmpLifecycleTests)
endif()

# OWN stereo transaction over the qualified new mono driver/lifecycle.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedD30StarAmpStereoTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereoTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpStereoTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpStereoTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpStereoTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-d30-star-amp-stereo COMMAND RecoveredPreparedD30StarAmpStereoTests)

    add_executable(RecoveredPreparedD30StarAmpStereoFalseTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereoFalseTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpStereoFalseTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpStereoFalseTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpStereoFalseTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf)
    target_link_options(RecoveredPreparedD30StarAmpStereoFalseTests PRIVATE
        "-Wl,-map,${CMAKE_BINARY_DIR}/prepared-d30-star-stereo-false-link.map")
    add_test(NAME recovered-prepared-d30-star-amp-stereo-false COMMAND RecoveredPreparedD30StarAmpStereoFalseTests)
endif()

# Paired lifecycle and last-accepted RAW physical24 cache; no Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedD30StarAmpPairControlTests
        dsp/amps/mac/RecoveredPreparedD30StarAmpPairControlTests.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpPairControl.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmpLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedD30StarAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp)
    target_include_directories(RecoveredPreparedD30StarAmpPairControlTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_link_libraries(RecoveredPreparedD30StarAmpPairControlTests PRIVATE RecoveredDsp)
    target_compile_options(RecoveredPreparedD30StarAmpPairControlTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-d30-star-amp-pair-control COMMAND RecoveredPreparedD30StarAmpPairControlTests)
endif()

# Explicit OWN Mac D30/Star + Lead PE profile in the real device-free graph.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(NativeMacAmpIntegrationTests dsp/NativeMacAmpIntegrationTests.cpp)
    target_link_libraries(NativeMacAmpIntegrationTests PRIVATE RecoveredDsp)
    target_compile_options(NativeMacAmpIntegrationTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME native-mac-amp-integration COMMAND NativeMacAmpIntegrationTests)
endif()

# Isolated static Mac Lead path1 front conditioner, with independent OWN A64
# math. No RecoveredDsp/app selection or Original-runtime qualification.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath1ConditionerTests
        dsp/amps/mac/RecoveredMacLeadPath1ConditionerTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S)
    target_include_directories(RecoveredMacLeadPath1ConditionerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath1ConditionerTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath1ConditionerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path1-conditioner COMMAND RecoveredMacLeadPath1ConditionerTests)
endif()

# Independent OWN network/core proof; explicit state and scratch, no Native/app
# selection, Source runtime, owner/lifecycle or back-model qualification.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath1NetworkTests
        dsp/amps/mac/RecoveredMacLeadPath1NetworkTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/drives/RecoveredDriveRecurrent.cpp)
    target_include_directories(RecoveredMacLeadPath1NetworkTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath1NetworkTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath1NetworkTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path1-network COMMAND RecoveredMacLeadPath1NetworkTests)
endif()

# Exact normal numeric projection-reset effect and Raw4 BACK, with independently
# authored OWN references; no Source constructor/owner or Native/app admission.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath1BackPreparationTests
        dsp/amps/mac/RecoveredMacLeadPath1BackPreparationTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath1ProjectionResetReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadPath1BackPreparationTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath1BackPreparationTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath1BackPreparationTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path1-back-preparation COMMAND RecoveredMacLeadPath1BackPreparationTests)
endif()

# Source-static normal inner callbacks and Raw21 category/embedding assembly;
# independently authored OWN arithmetic. No public owner or Native admission.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath1ControlsTests
        dsp/amps/mac/RecoveredMacLeadPath1ControlsTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S)
    target_include_directories(RecoveredMacLeadPath1ControlsTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath1ControlsTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath1ControlsTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path1-controls COMMAND RecoveredMacLeadPath1ControlsTests)
endif()

# Full prepared model2/path1 body in its delimited Source order. Explicit OWN
# state/levels; no owner/prepare, router or Native/app selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath1ActiveTests
        dsp/amps/mac/RecoveredMacLeadPath1ActiveTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadPath1ActiveTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath1ActiveTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath1ActiveTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path1-active COMMAND RecoveredMacLeadPath1ActiveTests)
endif()

# Separate model2/path0 MLP21/MLP4 and projections192/96. Source-static data
# identity and independent OWN math, no core/owner/Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath0ConditionerTests
        dsp/amps/mac/RecoveredMacLeadPath0ConditionerTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S)
    target_include_directories(RecoveredMacLeadPath0ConditionerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath0ConditionerTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath0ConditionerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path0-conditioner COMMAND RecoveredMacLeadPath0ConditionerTests)
endif()

# Normal inline path0 Front2x16/Back1x16 OWN kernels. Preserves fixed3x16 tails;
# no existing core3 change, Original runtime or Native/app selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath0NetworkTests
        dsp/amps/mac/RecoveredMacLeadPath0NetworkTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S)
    target_include_directories(RecoveredMacLeadPath0NetworkTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath0NetworkTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath0NetworkTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path0-network COMMAND RecoveredMacLeadPath0NetworkTests)
endif()

# Normal path0 callbacks and complete prepared Front2x16/Back1x16 body, with
# independent OWN math. Explicit semantic state; no owner or Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPath0ActiveTests
        dsp/amps/mac/RecoveredMacLeadPath0ActiveTests.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S)
    target_include_directories(RecoveredMacLeadPath0ActiveTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPath0ActiveTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPath0ActiveTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-path0-active COMMAND RecoveredMacLeadPath0ActiveTests)
endif()

# Normal Lead public/E13/Mono12 forwarding and selector scheduling, isolated
# from neural owner/prepare/Native selection; independent OWN math references.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadOwnerControlsTests
        dsp/amps/mac/RecoveredMacLeadOwnerControlsTests.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S)
    target_include_directories(RecoveredMacLeadOwnerControlsTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadOwnerControlsTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadOwnerControlsTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-owner-controls COMMAND RecoveredMacLeadOwnerControlsTests)
endif()

# Complete prepared Lead control->four conditions->three Audio2 passes and
# explicit numeric body compositions. No whole prepare/router/Native selection.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPreparedOwnerTests
        dsp/amps/mac/RecoveredMacLeadPreparedOwnerTests.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadPreparedOwnerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPreparedOwnerTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPreparedOwnerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-prepared-owner COMMAND RecoveredMacLeadPreparedOwnerTests)
endif()

# Prepared Lead submixer: one shared alignment history, exact body choice,
# both fades/ordered mix/tail/external gains. No outer Amp3 or Native binding.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPreparedMixerTests
        dsp/amps/mac/RecoveredMacLeadPreparedMixerTests.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/OwnedMacLeadMixerArithmetic.S
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadPreparedMixerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPreparedMixerTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPreparedMixerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-prepared-mixer COMMAND RecoveredMacLeadPreparedMixerTests)
endif()

# Numeric Lead prepare: neural reset plus real conditions, internal presnaps,
# selector/history; external Audio2 presnap is a distinct caller effect.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadPrepareEffectsTests
        dsp/amps/mac/RecoveredMacLeadPrepareEffectsTests.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/OwnedMacLeadMixerArithmetic.S
        dsp/amps/mac/OwnedMacLeadPrepareArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath1ProjectionResetReference.S
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadPrepareEffectsTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadPrepareEffectsTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadPrepareEffectsTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-prepare-effects COMMAND RecoveredMacLeadPrepareEffectsTests)
endif()

# Narrow Lead cold operational defaults; independent byte-mask table and
# fresh/warm prepared control/mixer continuations. No app/Native binding.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredMacLeadColdOwnerTests
        dsp/amps/mac/RecoveredMacLeadColdOwnerTests.cpp
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/OwnedMacLeadMixerArithmetic.S
        dsp/amps/mac/OwnedMacLeadPrepareArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath1ProjectionResetReference.S
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S)
    target_include_directories(RecoveredMacLeadColdOwnerTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredMacLeadColdOwnerTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredMacLeadColdOwnerTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-mac-lead-cold-owner COMMAND RecoveredMacLeadColdOwnerTests)
endif()

# Complete OWN Mac Amp3 mono/fresh-warm transaction and separate finite-false
# boundary qualification. Direct sources; no uninstrumented DSP library.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedMacAmpTests
        dsp/amps/mac/RecoveredPreparedMacAmpTests.cpp
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/amps/mac/OwnedMacLeadOwnerControlReference.S
        dsp/amps/mac/OwnedMacGainControlArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath0ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath1ControlsReference.S
        dsp/amps/mac/OwnedMacLeadPath0ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1ConditionerReference.S
        dsp/amps/mac/OwnedMacLeadPath1BackReference.S
        dsp/amps/mac/OwnedMacLeadPath0NetworkReference.S
        dsp/amps/mac/OwnedMacLeadPath1NetworkReference.S
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/OwnedMacLeadMixerArithmetic.S
        dsp/amps/mac/OwnedMacLeadPrepareArithmetic.S
        dsp/amps/mac/OwnedMacLeadPath1ProjectionResetReference.S
        dsp/amps/mac/RecoveredPreparedMacAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacStarActive.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp)
    target_include_directories(RecoveredPreparedMacAmpTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredPreparedMacAmpTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredPreparedMacAmpTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-mac-amp COMMAND RecoveredPreparedMacAmpTests)
    add_executable(RecoveredPreparedMacAmpFalseTests
        dsp/amps/mac/RecoveredPreparedMacAmpFalseTests.cpp
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/RecoveredPreparedMacAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp)
    target_include_directories(RecoveredPreparedMacAmpFalseTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredPreparedMacAmpFalseTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredPreparedMacAmpFalseTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-mac-amp-false COMMAND RecoveredPreparedMacAmpFalseTests)
endif()

# Three-Mac-amp stereo transaction, paired lifecycle/cache, and separate
# finite-false boundary. Direct C++ sources for sanitizer coverage.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    add_executable(RecoveredPreparedMacAmpStereoPairTests
        dsp/amps/mac/RecoveredPreparedMacAmpStereoPairTests.cpp
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/RecoveredPreparedMacAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacStarActive.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpPairControl.cpp)
    target_include_directories(RecoveredPreparedMacAmpStereoPairTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredPreparedMacAmpStereoPairTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredPreparedMacAmpStereoPairTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-mac-amp-stereo-pair COMMAND RecoveredPreparedMacAmpStereoPairTests)
    add_executable(RecoveredPreparedMacAmpStereoFalseTests
        dsp/amps/mac/RecoveredPreparedMacAmpStereoFalseTests.cpp
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/RecoveredPreparedMacAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpPairControl.cpp)
    target_include_directories(RecoveredPreparedMacAmpStereoFalseTests PRIVATE "${RECONSTRUCTION_ROOT}")
    target_compile_features(RecoveredPreparedMacAmpStereoFalseTests PRIVATE cxx_std_20)
    target_compile_options(RecoveredPreparedMacAmpStereoFalseTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME recovered-prepared-mac-amp-stereo-false COMMAND RecoveredPreparedMacAmpStereoFalseTests)
endif()

# Complete three-Mac-amp Native profile. Existing arithmetic profiles remain
# available; only owned C++ production enters the DSP library,not test/OWN.S.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    target_compile_features(RecoveredDsp PRIVATE cxx_std_20)
    get_target_property(RELOADED_EXISTING_DSP_SOURCES RecoveredDsp SOURCES)
    set(RELOADED_COMPLETE_MAC_AMP_SOURCES
        dsp/amps/mac/RecoveredMacLeadColdOwner.cpp
        dsp/amps/mac/RecoveredMacLeadPrepareEffects.cpp
        dsp/amps/mac/RecoveredMacLeadPath0ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedMixer.cpp
        dsp/amps/mac/RecoveredMacLeadPreparedOwner.cpp
        dsp/amps/mac/RecoveredMacLeadOwnerControls.cpp
        dsp/amps/mac/RecoveredMacStarParameter.cpp
        dsp/amps/mac/RecoveredMacGainControls.cpp
        dsp/amps/mac/RecoveredMacStarCurrentMaster.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Controls.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Conditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1BackConditioner.cpp
        dsp/amps/mac/RecoveredMacLeadPath1ProjectionReset.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Network.cpp
        dsp/amps/mac/RecoveredMacLeadPath0Active.cpp
        dsp/amps/mac/RecoveredMacLeadPath1Active.cpp
        dsp/amps/mac/RecoveredMacMonoGain.cpp
        dsp/RecoveredRingDelay.cpp
        dsp/amps/mac/RecoveredPreparedMacAmp.cpp
        dsp/amps/mac/RecoveredMacD30ColdOwner.cpp
        dsp/amps/mac/RecoveredMacD30Lifecycle.cpp
        dsp/amps/mac/RecoveredMacD30Owner.cpp
        dsp/amps/mac/RecoveredMacD30Model.cpp
        dsp/amps/mac/RecoveredMacD30MasterCurrent.cpp
        dsp/amps/mac/RecoveredMacD30Active.cpp
        dsp/amps/mac/RecoveredMacD30Core.cpp
        dsp/amps/mac/RecoveredMacD30Conditioner.cpp
        dsp/amps/mac/RecoveredMacStarOwner.cpp
        dsp/amps/mac/RecoveredMacStarLifecycle.cpp
        dsp/amps/mac/RecoveredMacStarActive.cpp
        dsp/amps/mac/RecoveredMacStarCore.cpp
        dsp/amps/mac/RecoveredMacStarControlMapping.cpp
        dsp/amps/mac/RecoveredMacAmpNetworkCore.cpp
        dsp/amps/mac/RecoveredMacAmpRouting.cpp
        dsp/amps/mac/RecoveredMacAmpRoutingLifecycle.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpStereo.cpp
        dsp/amps/mac/RecoveredPreparedMacAmpPairControl.cpp)
    foreach(RELOADED_MAC_SOURCE IN LISTS RELOADED_COMPLETE_MAC_AMP_SOURCES)
        if(NOT RELOADED_MAC_SOURCE IN_LIST RELOADED_EXISTING_DSP_SOURCES)
            target_sources(RecoveredDsp PRIVATE "${RELOADED_MAC_SOURCE}")
        endif()
    endforeach()
    set_property(SOURCE ${RELOADED_COMPLETE_MAC_AMP_SOURCES} APPEND PROPERTY
        COMPILE_OPTIONS -fno-builtin-tanhf -fno-builtin-__exp10f)
    add_executable(NativeThreeMacAmpIntegrationTests dsp/NativeThreeMacAmpIntegrationTests.cpp)
    target_link_libraries(NativeThreeMacAmpIntegrationTests PRIVATE RecoveredDsp)
    target_compile_options(NativeThreeMacAmpIntegrationTests PRIVATE
        -fno-fast-math -ffp-contract=off -fno-builtin-tanhf -fno-builtin-__exp10f -Wno-deprecated-declarations)
    add_test(NAME native-three-mac-amp-integration COMMAND NativeThreeMacAmpIntegrationTests)
endif()

# Private explicit drives-neural composition proposal; no factory/runtime harness.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    add_executable(MacDriveNeuralIntegrationTests dsp/drives/MacDriveNeuralIntegrationTests.cpp)
    target_link_libraries(MacDriveNeuralIntegrationTests PRIVATE RecoveredDsp)
    target_compile_options(MacDriveNeuralIntegrationTests PRIVATE -frounding-math)
    add_test(NAME mac-drive-neural-integration COMMAND MacDriveNeuralIntegrationTests)
endif()

# Explicit app-composition adendum: ordinary host tanhf remains a real call in
# every consumer TU that may emit the external-inline provider from its header.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(RecoveredDsp INTERFACE -fno-builtin-tanhf)
    endif()
    juce_add_console_app(MacDriveAppCompositionTests PRODUCT_NAME "Mac Drive App Composition Tests")
    target_sources(MacDriveAppCompositionTests PRIVATE app/MacDriveAppCompositionTests.cpp
        app/MacDriveAppIdentityA.cpp app/MacDriveAppIdentityB.cpp)
    target_compile_definitions(MacDriveAppCompositionTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_compile_options(MacDriveAppCompositionTests PRIVATE -fno-fast-math -ffp-contract=off -frounding-math -fno-builtin-tanhf)
    target_link_libraries(MacDriveAppCompositionTests PRIVATE RecoveredDsp juce::juce_data_structures juce::juce_recommended_config_flags)
    add_test(NAME mac-drive-app-composition COMMAND MacDriveAppCompositionTests)
endif()

# Private Transpose processing-only candidate; no new FP scope or cold claim.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    target_sources(RecoveredDsp PRIVATE dsp/transpose/mac/RecoveredMacTransposeProcessing.cpp)
    set_property(SOURCE dsp/transpose/RecoveredTranspose.cpp dsp/transpose/mac/RecoveredMacTransposeProcessing.cpp
        APPEND PROPERTY COMPILE_OPTIONS -frounding-math)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(RecoveredDsp INTERFACE -fno-builtin-cosf)
    endif()
    juce_add_console_app(MacTransposeProcessingIntegrationTests PRODUCT_NAME "Mac Transpose Processing Integration Tests")
    target_sources(MacTransposeProcessingIntegrationTests PRIVATE app/MacTransposeProcessingIntegrationTests.cpp
        app/MacTransposeBindingIdentityA.cpp app/MacTransposeBindingIdentityB.cpp)
    target_compile_definitions(MacTransposeProcessingIntegrationTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_compile_options(MacTransposeProcessingIntegrationTests PRIVATE -fno-fast-math -ffp-contract=off -frounding-math -fno-builtin-cosf)
    target_link_libraries(MacTransposeProcessingIntegrationTests PRIVATE RecoveredDsp juce::juce_data_structures juce::juce_recommended_config_flags)
    add_test(NAME mac-transpose-processing-integration COMMAND MacTransposeProcessingIntegrationTests)
endif()

# Root composition: separately reviewed Tone leaf in the same private DSP.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    target_sources(RecoveredDsp PRIVATE dsp/compressor/mac/RecoveredMacCompTone.cpp)
    set_property(SOURCE dsp/compressor/mac/RecoveredMacCompTone.cpp
        APPEND PROPERTY COMPILE_OPTIONS -fno-fast-math -ffp-contract=off -frounding-math)
endif()

# Partial Tape processing only. Portable context keeps PE selection unchanged.
target_sources(RecoveredDsp PRIVATE dsp/timefx/tape/RecoveredTapeProcessing.cpp)
set_property(SOURCE dsp/timefx/tape/RecoveredTapeProcessing.cpp APPEND PROPERTY
    COMPILE_OPTIONS -fno-fast-math -ffp-contract=off -frounding-math)
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    target_sources(RecoveredDsp PRIVATE dsp/timefx/tape/mac/RecoveredMacTapeProcessing.cpp)
    set_property(SOURCE dsp/timefx/tape/mac/RecoveredMacTapeProcessing.cpp APPEND PROPERTY
        COMPILE_OPTIONS -fno-fast-math -ffp-contract=off -frounding-math)
    juce_add_console_app(MacTapeProcessingIntegrationTests PRODUCT_NAME "Mac Tape Processing Integration Tests")
    target_sources(MacTapeProcessingIntegrationTests PRIVATE app/MacTapeProcessingIntegrationTests.cpp)
    target_compile_definitions(MacTapeProcessingIntegrationTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_compile_options(MacTapeProcessingIntegrationTests PRIVATE -fno-fast-math -ffp-contract=off -frounding-math)
    target_link_libraries(MacTapeProcessingIntegrationTests PRIVATE RecoveredDsp juce::juce_data_structures juce::juce_recommended_config_flags)
    add_test(NAME mac-tape-processing-integration COMMAND MacTapeProcessingIntegrationTests)
endif()

# Complete the source set used by the macOS ARM64 renderer for a standalone build.
if(APPLE AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
    target_compile_options(RecoveredDsp PRIVATE -frounding-math -fno-builtin-__exp10f)
    target_sources(RecoveredDsp PRIVATE
        dsp/ExperimentalMacStockCab.cpp
        dsp/compressor/mac/RecoveredMacCompToneRate.cpp
        dsp/mac_bank_controls_v1/Controls.cpp
        dsp/mac_cab_v1/Assets.cpp
        dsp/mac_cab_v1/Channel.cpp
        dsp/mac_cab_v1/IRUpdate.cpp
        dsp/mac_ir_controls_v1/Controls.cpp
        dsp/mac_main_v1/Main.cpp
        dsp/mac_room_composition_v1/WideControls.cpp
        dsp/mac_room_initialization_v1/ChannelPrepare.cpp
        dsp/mac_room_initialization_v1/ColdProjection.cpp
        dsp/mac_room_prepare_v1/FDNPrepare.cpp
        dsp/mac_room_prepare_v1/Filter.cpp
        dsp/mac_room_prepare_v1/FilterPair.cpp
        dsp/mac_room_prepare_v1/WidePrepare.cpp
        dsp/mac_room_v1/Helpers.cpp
        dsp/mac_room_v1/Primitives.cpp
        dsp/mac_room_v1/Room.cpp
        dsp/mac_room_v1/StockRoom.cpp
        dsp/mac_room_v1/Wave.cpp
        dsp/timefx/late/mac/RecoveredMacReverbAMix.cpp
        dsp/timefx/late/mac/RecoveredMacReverbArithmetic.cpp
        dsp/timefx/late/mac/RecoveredMacReverbBInput.cpp
        dsp/timefx/late/mac/RecoveredMacReverbEarlyArithmetic.cpp
        dsp/timefx/late/mac/RecoveredMacReverbEarlyProcessing.cpp
        dsp/timefx/late/mac/RecoveredMacReverbPredelayProcessing.cpp
        dsp/timefx/late/mac/RecoveredMacReverbProcessing.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeConditioner.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeNetwork.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeOuter.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeReciprocal.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeSaturationAdapter.cpp
        dsp/timefx/tape/mac/RecoveredMacTapeWowFlutter.cpp)
    add_executable(MacCompProcessingRearmTests app/MacCompProcessingRearmTests.cpp)
    target_link_libraries(MacCompProcessingRearmTests PRIVATE RecoveredDsp)
    add_test(NAME mac-comp-processing-rearm COMMAND MacCompProcessingRearmTests)
    juce_add_console_app(MacReverbPrimitivesIntegrationTests PRODUCT_NAME "Mac Reverb Profile Integration Tests")
    target_sources(MacReverbPrimitivesIntegrationTests PRIVATE app/MacReverbPrimitivesIntegrationTests.cpp)
    target_compile_definitions(MacReverbPrimitivesIntegrationTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_compile_options(MacReverbPrimitivesIntegrationTests PRIVATE -frounding-math)
    target_link_libraries(MacReverbPrimitivesIntegrationTests PRIVATE RecoveredDsp juce::juce_data_structures juce::juce_recommended_config_flags)
    add_test(NAME mac-reverb-primitives-integration COMMAND MacReverbPrimitivesIntegrationTests)
endif()
