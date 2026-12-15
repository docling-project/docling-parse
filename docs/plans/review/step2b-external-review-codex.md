**APPROVE WITH CHANGES.** The Python separation looks sound, but the native test has a new race and the no-Python proof does not compile all the moved engine classes.

1. **Should-fix — cancellation test lost essential synchronisation.**  
   [test_threaded_cancellation.cpp:119](<repo>/tests/cpp/test_threaded_cancellation.cpp:119) launches the helper before the main thread calls `unload_document`. Previously, acquiring the GIL kept that helper blocked until unload entered its join. Now the helper can call `unload_all_documents` first, enter the join itself, and wait for the worker whose release occurs only after that call returns. The main unload can then throw, or the worker’s timeout can terminate the test.  
   **Fix:** explicitly signal when the first unload has entered its join before permitting the helper’s competing unload. A narrow test hook is preferable to a sleep.

2. **Should-fix — the no-Python proof omits the concrete engine.**  
   [CMakeLists.txt:189](<repo>/CMakeLists.txt:189) defines an INTERFACE core target. The native cancellation test includes only the base and supplies a fake worker ([test_threaded_cancellation.cpp:11](<repo>/tests/cpp/test_threaded_cancellation.cpp:11)). No OFF-path target includes `docling_threaded_parser.h`, `docling_threaded_renderer.h`, or `docling_editor.h`; those compile through the Python module. Consequently, an accidental Python dependency in those headers could escape the reported proof.  
   **Fix:** add one small native smoke case that constructs all three classes and exercises span loading followed by worker processing after the caller’s buffer is gone. Include it in the OFF build and ctest run.

3. **Should-fix — resource-path initialisation is thread-safe; resource-data initialisation is not.**  
   Every threaded constructor calls the shared font initialiser ([docling_threaded_base.h:233](<repo>/src/engine/docling_threaded_base.h:233)). Its shared tables use ordinary `initialized` booleans and mutable maps, for example [glyphs.h:123](<repo>/src/parse/pdf_resources/page_font/glyphs.h:123). The editor’s separate `once_flag` does not coordinate with threaded constructors ([docling_editor.h:455](<repo>/src/engine/docling_editor.h:455)). Two native callers constructing their first engines concurrently can therefore initialise the same maps concurrently. Python previously serialised these constructors through the GIL.  
   **Fix:** put the once-only guard around the shared resource-data initialisation itself, covering parser, renderer, and editor callers. Document the internal setter as startup-only; its assignment also has no synchronisation with readers. Add a cold-start concurrency check.

4. **Minor — the new ctest property exceeds the declared CMake minimum.**  
   [CMakeLists.txt:262](<repo>/CMakeLists.txt:262) uses `ENVIRONMENT_MODIFICATION`, introduced in CMake 3.22, while the project declares 3.12. On an older otherwise usable CMake, an inherited override remains set and breaks the library-relative case.  
   **Fix:** use `ENVIRONMENT "DOCLING_PDF_RESOURCES="`; the implementation already treats an empty value as unset. No version-floor change is needed for this.

5. **Minor — published reproduction commands still omit the resource override.**  
   For example, [the bo767 reproduction block:57](<repo>/docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/index.md:57) invokes the current `build/run_scaling.exe` without setting the variable. The generator was fixed, but existing blocks still fail with a newly built executable and a clean environment.  
   **Fix:** add the export or a prerequisite note to the existing reproduction instructions. Preserve the recorded measurements.

6. **Minor — §13.5 contains an invalid command spelling.**  
   [standalone-multilanguage-bindings.md:410](<repo>/docs/plans/standalone-multilanguage-bindings.md:410) says `cibuildwheel --platforms linux`.  
   **Fix:** use `cibuildwheel --platform linux`.

**CI recommendation:** Yes—change the existing native-test step to configure `DOCLING_PDF_BUILD_PYTHON=OFF` in its own build directory, enable the existing native test groups, build them, and run ctest without the name filter. Add the Python/pybind11 package-disabling flags as a regression guard. This is proportionate protection for the central exit requirement, not over-engineering. Keeping the directory separate also avoids leaving Python disabled in the wheel build’s cache. A new container job is unnecessary for this step.

**Checked and found correct:**

- No remaining Python includes or calls appeared in the core source search. Python discovery, module creation, and installation are guarded by the new option. `threaded_cancellation` no longer needs an interpreter or Python executable argument. The remaining `src/pybind/` layout follows L25.
- The byte conversion makes one native ingestion copy. The binding’s `bytes` owner survives the synchronous copy; the decoder retains the resulting `shared_ptr<string>` for later worker reads. No Python callback runs under the queue lock. The private bad-input ordering change is acceptable within L25.
- Both unload methods and destruction have binding-side GIL guards for both engine types. Other blocking result reads already release it. Native workers contain no Python callbacks requiring the GIL, and return conversion occurs after reacquisition.
- The four heartbeat tests meaningfully check GIL release, with reported negative controls. They remain timing-sensitive and do not independently cover `unload_all`. Removing the C++ GIL assertion is appropriate; losing its ordering is finding 1.
- Setter/environment/library lookup precedence is correct for startup use. The function address supplied to `dladdr` belongs to the containing image; hidden visibility supports the wheel case. POSIX paths retain native bytes. The Windows branch uses wide APIs, handles truncation, and has no obvious defect by inspection.
- The wheel-relative directory matches the previous package-relative directory. Missing-directory diagnostics retain the attempted path. Saved wheel logs include failure with assets removed and recovery through the override.
- `setup.py`, `local_build.py`, wheel workflows, and system-dependency machinery are unchanged. The moved environment-path helper reuses existing code; the GIL guard and deleter are justified. No speculative feature addition stood out.
- L26/L27 and §13.5 consistently distinguish local ARM evidence, emulated Windows x64 execution, and deferred native x86/CI evidence. L27 intentionally supersedes L26’s older firewall scope.

The saved configure traces, build summaries, and ctest logs support the reported bundled no-Python result. The Linux container method is stronger than hiding Python from macOS `PATH`; neither addresses finding 2. The structure and memory probes were built but are not among the 11 ctest cases.

**Not checked:** I made no file changes and ran no builds, installations, or tests; platform results and negative controls were inspected as saved evidence.  
**Remaining risk:** Windows compilation, sanitizers, and the broader platform matrix remain unverified; fix findings 1–3 before treating the native-core exit as complete.