# tr-op25 — GNU Radio 3.10 op25_repeater fork
#
# Standalone build of the op25 P25/DMR digital-radio decoder blocks.
# See README.md for lineage and attribution.

cmake_minimum_required(VERSION 3.16)
project(tr-op25
    VERSION 0.1.0
    DESCRIPTION "op25_repeater GNU Radio blocks — GR 3.10 fork with NXDN"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(GNUInstallDirs)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---- Build options -------------------------------------------------------
option(OP25_AMBE_TONES      "Enable AMBE tone synthesis"  ON)
option(OP25_NID_PARITY_CHECK "Enable P25 NID parity check" OFF)

# ---- Dependencies --------------------------------------------------------
find_package(Gnuradio 3.10 REQUIRED
    COMPONENTS runtime filter analog blocks fft pmt)
find_package(Boost REQUIRED COMPONENTS system thread log log_setup)

# op25 headers gate behavior on a packed GNURADIO_VERSION integer.
math(EXPR GNURADIO_VERSION
    "(${Gnuradio_VERSION_MAJOR} / 10) << 20 |
     (${Gnuradio_VERSION_MAJOR} % 10) << 16 |
     (${Gnuradio_VERSION_MINOR} / 10) << 12 |
     (${Gnuradio_VERSION_MINOR} % 10) <<  8 |
     (${Gnuradio_VERSION_PATCH} / 10) <<  4 |
     (${Gnuradio_VERSION_PATCH} % 10)")
message(STATUS "tr-op25: GNU Radio ${Gnuradio_VERSION} (packed=${GNURADIO_VERSION})")

# gnuradio-network is a separate component from GR 3.10 onward.
find_library(GR_NETWORK_LIBRARY gnuradio-network)

# ---- The op25_repeater shared library ------------------------------------
# Explicit source list (not a glob): several .cc files in lib/ are
# standalone test/benchmark utilities and must NOT be compiled in.
set(OP25_SOURCES
    lib/ambe_encoder_sb_impl.cc
    lib/dmr_bs_tx_bb_impl.cc
    lib/ysf_tx_sb_impl.cc
    lib/dstar_tx_sb_impl.cc
    lib/vocoder_impl.cc
    lib/gardner_cc_impl.cc
    lib/costas_loop_cc_impl.cc
    lib/p25_frame_assembler_impl.cc
    lib/frame_assembler_impl.cc
    lib/analog_udp_impl.cc
    lib/rmsagc_ff_impl.cc
    lib/fsk4_slicer_fb_impl.cc
    lib/iqfile_source_impl.cc
    lib/fsk4_demod_ff_impl.cc
    lib/bch.cc
    lib/rs.cc
    lib/p25_framer.cc
    lib/p25p1_fdma.cc
    lib/p25_crypt_algs.cc
    lib/p25p1_voice_encode.cc
    lib/p25p1_voice_decode.cc
    lib/p25p2_framer.cc
    lib/p25p2_isch.cc
    lib/p25p2_duid.cc
    lib/p25p2_sync.cc
    lib/p25p2_tdma.cc
    lib/p25p2_vf.cc
    lib/imbe_decoder.cc
    lib/software_imbe_decoder.cc
    lib/ambe.c
    lib/mbelib.c
    lib/ecc.c
    lib/imbe7200x4400.c
    lib/imbe7100x4400.c
    lib/ambe_encoder.cc
    lib/rx_sync.cc
    lib/rx_smartnet.cc
    lib/rx_subchannel.cc
    lib/rx_edacs.cc
    lib/edacs_bch.cc
    lib/rx_provoice.cc
    lib/hamming.cc
    lib/golay2087.cc
    lib/bptc19696.cc
    lib/trellis.cc
    lib/dmr_cai.cc
    lib/dmr_slot.cc
    lib/nxdn.cc
    lib/op25_audio.cc
    lib/op25_timer.cc
    lib/CCITTChecksumReverse.cpp
    lib/imbe_vocoder/aux_sub.cc
    lib/imbe_vocoder/basicop2.cc
    lib/imbe_vocoder/ch_decode.cc
    lib/imbe_vocoder/ch_encode.cc
    lib/imbe_vocoder/dc_rmv.cc
    lib/imbe_vocoder/decode.cc
    lib/imbe_vocoder/dsp_sub.cc
    lib/imbe_vocoder/encode.cc
    lib/imbe_vocoder/imbe_vocoder.cc
    lib/imbe_vocoder/math_sub.cc
    lib/imbe_vocoder/pe_lpf.cc
    lib/imbe_vocoder/pitch_est.cc
    lib/imbe_vocoder/pitch_ref.cc
    lib/imbe_vocoder/qnt_sub.cc
    lib/imbe_vocoder/rand_gen.cc
    lib/imbe_vocoder/sa_decode.cc
    lib/imbe_vocoder/sa_encode.cc
    lib/imbe_vocoder/sa_enh.cc
    lib/imbe_vocoder/tbls.cc
    lib/imbe_vocoder/uv_synt.cc
    lib/imbe_vocoder/v_synt.cc
    lib/imbe_vocoder/v_uv_det.cc
)

add_library(gnuradio-op25_repeater SHARED ${OP25_SOURCES})
add_library(tr-op25::op25_repeater ALIAS gnuradio-op25_repeater)

set_target_properties(gnuradio-op25_repeater PROPERTIES
    VERSION   ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR}
    DEFINE_SYMBOL "gnuradio_op25_repeater_EXPORTS")

target_include_directories(gnuradio-op25_repeater
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/lib
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/imbe_vocoder)

target_compile_definitions(gnuradio-op25_repeater PRIVATE
    GNURADIO_VERSION=${GNURADIO_VERSION}
    EZPWD_NO_EXCEPTS
    $<$<NOT:$<BOOL:${OP25_AMBE_TONES}>>:DISABLE_AMBE_TONES>
    $<$<NOT:$<BOOL:${OP25_NID_PARITY_CHECK}>>:DISABLE_NID_PARITY_CHECK>)

target_link_libraries(gnuradio-op25_repeater
    PUBLIC
        gnuradio::gnuradio-runtime
        gnuradio::gnuradio-filter
        gnuradio::gnuradio-analog
        gnuradio::gnuradio-blocks
        gnuradio::gnuradio-pmt
        Boost::system Boost::thread Boost::log Boost::log_setup)
if(GR_NETWORK_LIBRARY)
    target_link_libraries(gnuradio-op25_repeater PUBLIC ${GR_NETWORK_LIBRARY})
endif()

# ---- Install -------------------------------------------------------------
install(TARGETS gnuradio-op25_repeater
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/op25_repeater
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

# ---- Tests ---------------------------------------------------------------
option(OP25_BUILD_TESTS "Build decoder unit tests" OFF)
if(OP25_BUILD_TESTS)
    enable_testing()
    foreach(t edacs_test provoice_test)
        add_executable(${t} tests/${t}.cc)
        target_include_directories(${t} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/lib)
        target_link_libraries(${t} PRIVATE
            gnuradio-op25_repeater
            gnuradio::gnuradio-runtime
            gnuradio::gnuradio-pmt)
        add_test(NAME ${t} COMMAND ${t})
    endforeach()

    # capture-validation harnesses (built, not run as tests)
    foreach(h edacs_decode provoice_decode dmr_decode dmr_iq_decode nxdn_iq_decode)
        add_executable(${h} tools/${h}.cc)
        target_include_directories(${h} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/lib)
        target_compile_definitions(${h} PRIVATE GNURADIO_VERSION=${GNURADIO_VERSION})
        target_link_libraries(${h} PRIVATE
            gnuradio-op25_repeater
            gnuradio::gnuradio-runtime
            gnuradio::gnuradio-pmt)
    endforeach()
endif()
