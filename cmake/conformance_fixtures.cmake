# The conformance fixtures: cmake -P cmake/conformance_fixtures.cmake (or include() from CMakeLists.txt)
#
# Fills tests/conformance/ with the files of the conformance/ folder of the Hugging Face regression dataset at
# HF_DATASET_REVISION (tests/constants.py). The folder's listing (the dataset API's tree, with each file's LFS
# SHA-256) is saved beside the files as .listing.json and .hf_revision; while the pin stays, later runs check the
# files against it with no network and download only a missing or wrong file. Files the listing drops stay.
get_filename_component(dpdf_fixtures_repo "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(dpdf_fixtures_dir "${dpdf_fixtures_repo}/tests/conformance")
set(dpdf_fixtures_dataset "https://huggingface.co/datasets/docling-project/regression-dataset-for-docling-parse")
set(dpdf_fixtures_api "https://huggingface.co/api/datasets/docling-project/regression-dataset-for-docling-parse")

file(STRINGS "${dpdf_fixtures_repo}/tests/constants.py" dpdf_fixtures_revision
     REGEX "^HF_DATASET_REVISION = \"[0-9a-f]+\"")
string(REGEX REPLACE ".*\"([0-9a-f]+)\".*" "\\1" dpdf_fixtures_revision "${dpdf_fixtures_revision}")
if(NOT dpdf_fixtures_revision)
    message(FATAL_ERROR "no HF_DATASET_REVISION = \"<commit>\" line in tests/constants.py")
endif()

set(dpdf_fixtures_saved "")
if(EXISTS "${dpdf_fixtures_dir}/.hf_revision" AND EXISTS "${dpdf_fixtures_dir}/.listing.json")
    file(READ "${dpdf_fixtures_dir}/.hf_revision" dpdf_fixtures_saved)
endif()
if(NOT dpdf_fixtures_saved STREQUAL dpdf_fixtures_revision)
    # shortcut: one page of the tree API (up to 1000 entries); follow its Link header if the folder ever grows past.
    set(dpdf_fixtures_url "${dpdf_fixtures_api}/tree/${dpdf_fixtures_revision}/conformance")
    message(STATUS "downloading ${dpdf_fixtures_url}")
    file(DOWNLOAD "${dpdf_fixtures_url}" "${dpdf_fixtures_dir}/.listing.json.part"
         STATUS dpdf_fixtures_status TLS_VERIFY ON)
    list(GET dpdf_fixtures_status 0 dpdf_fixtures_code)
    if(NOT dpdf_fixtures_code EQUAL 0)
        file(REMOVE "${dpdf_fixtures_dir}/.listing.json.part")
        message(FATAL_ERROR "the conformance listing ${dpdf_fixtures_url} failed: ${dpdf_fixtures_status}")
    endif()
    file(RENAME "${dpdf_fixtures_dir}/.listing.json.part" "${dpdf_fixtures_dir}/.listing.json")
endif()

file(READ "${dpdf_fixtures_dir}/.listing.json" dpdf_fixtures_listing)
string(JSON dpdf_fixtures_count LENGTH "${dpdf_fixtures_listing}")
if(dpdf_fixtures_count EQUAL 0)
    message(FATAL_ERROR "tests/conformance/.listing.json: conformance/ is empty at ${dpdf_fixtures_revision}")
endif()
math(EXPR dpdf_fixtures_last "${dpdf_fixtures_count} - 1")
set(dpdf_fixtures_names "")  # the listed names, for cmake/source_release.cmake
foreach(dpdf_fixtures_i RANGE ${dpdf_fixtures_last})
    string(JSON dpdf_fixtures_path GET "${dpdf_fixtures_listing}" ${dpdf_fixtures_i} path)
    string(JSON dpdf_fixtures_hash ERROR_VARIABLE dpdf_fixtures_error
           GET "${dpdf_fixtures_listing}" ${dpdf_fixtures_i} lfs oid)
    if(dpdf_fixtures_error OR NOT dpdf_fixtures_path MATCHES "^conformance/([A-Za-z0-9_.-]+)$")
        message(FATAL_ERROR "tests/conformance/.listing.json: '${dpdf_fixtures_path}' is not a file of "
                            "conformance/ with an LFS SHA-256 (lfs.oid); the dataset's .gitattributes keeps "
                            "conformance/** in LFS")
    endif()
    set(dpdf_fixtures_name "${CMAKE_MATCH_1}")
    set(dpdf_fixtures_file "${dpdf_fixtures_dir}/${dpdf_fixtures_name}")
    list(APPEND dpdf_fixtures_names "${dpdf_fixtures_name}")
    if(EXISTS "${dpdf_fixtures_file}")
        file(SHA256 "${dpdf_fixtures_file}" dpdf_fixtures_actual)
        if(dpdf_fixtures_actual STREQUAL dpdf_fixtures_hash)
            continue()
        endif()
        if(dpdf_fixtures_saved STREQUAL dpdf_fixtures_revision)
            # Same pin, other bytes: a local edit before publishing (maintainers.md); it wins until the pin changes.
            message(WARNING "tests/conformance/${dpdf_fixtures_name} differs from the dataset's file at the pin; "
                            "keeping it")
            continue()
        endif()
    endif()
    # EXPECTED_HASH stops on a failed or wrong download (a wrong one leaves <name>.part, git-ignored).
    set(dpdf_fixtures_url "${dpdf_fixtures_dataset}/resolve/${dpdf_fixtures_revision}/conformance")
    message(STATUS "downloading ${dpdf_fixtures_url}/${dpdf_fixtures_name}")
    file(DOWNLOAD "${dpdf_fixtures_url}/${dpdf_fixtures_name}" "${dpdf_fixtures_file}.part"
         EXPECTED_HASH SHA256=${dpdf_fixtures_hash} TLS_VERIFY ON)
    file(RENAME "${dpdf_fixtures_file}.part" "${dpdf_fixtures_file}")
endforeach()
# Written last: an interrupted update keeps the old revision, so the next run replaces the files it did not reach.
file(WRITE "${dpdf_fixtures_dir}/.hf_revision" "${dpdf_fixtures_revision}")
