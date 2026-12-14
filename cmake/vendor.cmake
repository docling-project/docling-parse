# The pin of every bundled library, in one place: name, GitHub repository, tag or commit, and the SHA-256 of
# GitHub's archive of that tag or commit (https://github.com/<repository>/archive/<ref>.tar.gz).
#
# A source release (cmake/source_release.cmake) carries these archives, unmodified, as vendor/<name>-<ref>.tar.gz;
# when that file exists the build takes it (checked against the SHA-256), so it needs no network. Without it the
# build clones the repository at the ref, as before. After changing a ref, run the release script once: it prints
# the new archive's SHA-256 to record here.
#
# Included by CMakeLists.txt and by cmake/source_release.cmake (script mode), so only plain variables here.

set(DPDF_PINS asmjit blend2d cxxopts freetype jpeg json lcms2 loguru openjpeg qpdf utf8 utf8proc)

# Pinned alongside the blend2d commit below: asmjit generates blend2d's
# rasterization pipelines, so tracking master let an unrelated asmjit change
# shift rendered pixels between builds -- the renderer groundtruth is
# compared against stored PNGs, so that surfaces as a spurious regression.
# asmjit publishes no tags at all, so the pin has to be a commit SHA.
set(DPDF_PIN_asmjit asmjit/asmjit 0bd5787b54b575ed94bf32ac452153b34385c514
    8d642612b05d0fd932beee8bdb8c9559c675cb4d2db2946b9636a1fef32b3fb9)
# Pinned fork commit from docling/0.21.2-patches (blend2d/blend2d#275):
# upstream 6dbc2ce (0.21.2) with fixes #268, #270, #271, and #273.
# Keep the matching AsmJit pin above; update both deliberately.
# This fork revision is proposed upstream in:
# https://github.com/blend2d/blend2d/pull/275
# Once merged, switch back to blend2d/blend2d and pin a validated upstream
# master commit containing the fixes; check the matching AsmJit revision.
# (Noted beside the pin before: 08d76290aded4885aafacd89c59303283a72a118.)
set(DPDF_PIN_blend2d PeterStaar-IBM/blend2d 408cec025e6fc36a7bbd7f641968cc7584600dc5
    0731b0cabe892882dd8a934952cda6f6259086c9e478af712d2912863de68d6f)
set(DPDF_PIN_cxxopts jarro2783/cxxopts v3.3.1
    3bfc70542c521d4b55a46429d808178916a579b28d048bd8c727ee76c39e2072)
# VER-2-13-3 is affected by CVE-2026-23865, an integer overflow in
# tt_var_load_item_variation_store (src/truetype/ttgxvar.c) leading to an
# out-of-bounds read when parsing HVAR/VVAR/MVAR tables of OpenType
# variable fonts. Fixed in VER-2-14-2; VER-2-14-3 is the latest patch
# release of that line.
set(DPDF_PIN_freetype freetype/freetype VER-2-14-3
    dc49de6b01a266eef4876a4dd34d9842c475d3e28ff2eff63bd2fb760ab56261)
set(DPDF_PIN_jpeg libjpeg-turbo/libjpeg-turbo 3.1.1
    304165ae11e64ab752e9cfc07c37bfdc87abd0bfe4bc699e59f34036d9c84f72)
set(DPDF_PIN_json nlohmann/json v3.12.0
    4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187)
# lcms2.17 (and also 2.18) is affected by CVE-2026-41254 /
# GHSA-4xp6-rcgg-m9qq, an integer overflow in CubeSize (src/cmslut.c).
# Fixed in lcms2.19 (commits da6110b1, e0641b18); lcms2.19.1 is the
# latest release containing those fixes.
set(DPDF_PIN_lcms2 mm2/Little-CMS lcms2.19.1
    267705e278e2f7c2fb886c259dadcbaeb2be52748bcbc71c79f08aacacb7a709)
# Current master, because tag v2.1.0 does not have full make support, that was introduced later; this SHA also
# matches the system package .rpm https://koji.fedoraproject.org/koji/rpminfo?rpmID=40293153
set(DPDF_PIN_loguru emilk/loguru 4adaa185883e3c04da25913579c451d3c32cfac1
    1424f3ce814fa413e5fbdf2949994d455e3914560f958d2931ba869349a686a8)
# v2.5.3 (and also the latest tag v2.5.4) is affected by OSV-2025-219, a
# heap-buffer-overflow WRITE in opj_j2k_read_tile_header /
# opj_j2k_read_sod (OSS-Fuzz 403673832, severity HIGH). The fix is merged
# on master but no release tag contains it yet, so pin the fix commit
# directly: d33cbecc is the merge of uclouvain/openjpeg#1621 ("Fix heap
# buffer overflow in opj_j2k_read_sod") and contains the other OSV fixed
# commit 91d08b1 as a parent. Replace this with the v2.5.5+ tag once one
# is released.
set(DPDF_PIN_openjpeg uclouvain/openjpeg d33cbecc148d3affcdf403211fddc2cc5d442379
    96a2536da72b7878ce628aa567809123f53de858ed886344ea0af0cd5e487675)
set(DPDF_PIN_qpdf qpdf/qpdf v12.4.2
    88ddeb5f25c6e9156f3113fc3994d3a5e0cdfeee398cd09dd00fabc9dac9f573)
set(DPDF_PIN_utf8 nemtrif/utfcpp v4.0.6
    6920a6a5d6a04b9a89b2a89af7132f8acefd46e0c2a7b190350539e9213816c0)
# v2.11.3: Unicode 17.0, the Unicode version of the Python 3.15 NFKC that the
# port replaces (B47); v2.12.0 moves to Unicode 18.
set(DPDF_PIN_utf8proc JuliaStrings/utf8proc v2.11.3
    abfed50b6d4da51345713661370290f4f4747263ee73dc90356299dfc7990c78)

set(DPDF_VENDOR_DIR "${CMAKE_CURRENT_LIST_DIR}/../vendor")

# dpdf_source(<name> <var>): sets <var> to the download arguments for ExternalProject_Add or FetchContent, and
# <var>_REF to the pinned ref.
function(dpdf_source name var)
    list(GET DPDF_PIN_${name} 0 repository)
    list(GET DPDF_PIN_${name} 1 ref)
    list(GET DPDF_PIN_${name} 2 sha256)
    set(archive "${DPDF_VENDOR_DIR}/${name}-${ref}.tar.gz")
    if(EXISTS "${archive}")
        message(STATUS "${name}: ${archive}")
        # The archive's own times: equal times keep autotools (lcms2's configure) from regenerating anything.
        set(${var} URL "${archive}" URL_HASH SHA256=${sha256} DOWNLOAD_EXTRACT_TIMESTAMP TRUE PARENT_SCOPE)
    else()
        set(${var} GIT_REPOSITORY https://github.com/${repository}.git GIT_TAG ${ref} PARENT_SCOPE)
    endif()
    set(${var}_REF ${ref} PARENT_SCOPE)
endfunction()
