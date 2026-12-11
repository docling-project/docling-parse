# C++ reference

<!-- not-final: packaging | where the native install puts the header; recheck with the packaging step (Q150) -->

The C++ SDK is the header `include/docling_pdf.hpp`: namespace `docling_pdf`, C++20, header-only, built only on the
C API. The [native install](../getting_started/installation.md#native-build-with-cmake) puts it beside
`docling_pdf.h`. In a CMake build of the repository its target is `docling_pdf_sdk`.

Where to read it:

- [The API specification, §1.8](../api/spec.md#18-c-sdk) gives the SDK's rules: which classes copy and which only
  move, the column views, the errors as exceptions. Each later section gives the C++ form of every entry.
- The header itself.

!!! note "To be completed"
    A reference generated from the header will follow.
