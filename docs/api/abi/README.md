# The ABI record of 0.1 (L290)

A record of the C ABI that docling-pdf 0.1.0 ships, so that a later release can be compared with it. During 0.x
it is a record, not a gate: a new 0.x minor may change the ABI (spec §1.6). The check that fails on a change to a
core or shim item comes with the 1.0.0 freeze. `DPDF_ABI_VERSION` is `0`.

| File | What it holds |
|---|---|
| `docling_pdf-0.1.abi` | libabigail's `abidw` dump of `libdocling_pdf.so.0.1`: the exported functions, the public types and the layout of every public struct |
| `docling_pdf.suppr` | the suppressions the dump was made with: only what `include/docling_pdf.h` declares is kept |
| `exports-0.1.txt` | the 208 exported names, sorted, each with its class: `core-or-shim` (176), `provisional` (31, as spec §11 lists them) or `private` (`dpdf_private_page_render_export`, not part of the API) |

## How it was made

Linux arm64, an Ubuntu 24.04 container (GCC 13.3, `abigail-tools` 2.4), the source of the release in `/src`:

```sh
cmake -S /src -B /build -DCMAKE_BUILD_TYPE=RelWithDebInfo   # -O2 -g
cmake --build /build --target docling_pdf
abidw --suppressions /src/docs/api/abi/docling_pdf.suppr --no-corpus-path --no-show-locs \
      --no-comp-dir-path --out-file new.abi /build/libdocling_pdf.so.0.1
# no build paths in the record: make the file paths relative
sed -i -e "s|path='/build/|path='build/|g" -e "s|path='/src/|path='|g" new.abi
```

The dump is the same, byte for byte, when it is made again from the same build. Nine exported functions (eight
`*_retain` and `dpdf_bytes_release`) have the same code as another export; GCC folds such functions at `-O2`
(`-fipa-icf`, most likely the cause), and the dump lists them as symbols without a declaration. The dump also holds
the `private` export; a change to it is not an ABI change (spec §1.6).

The export list is `nm` over the same library; macOS (`nm -gU libdocling_pdf.dylib`, without the leading `_`) gives
the same 208 names. The class column comes from the header: a function is provisional when the comment just above
its declaration says `PROVISIONAL`.

```sh
nm -D --defined-only --extern-only /build/libdocling_pdf.so.0.1 | awk '{print $NF}' | sort > exports.txt
awk '
/^\/\*/ { if (!incomment) prov=0; incomment=1 }
incomment && /PROVISIONAL/ { prov=1 }
incomment && /\*\// { incomment=0; next }
incomment { next }
/^DPDF_API/ { match($0, /dpdf_[a-z0-9_]+\(/); print substr($0, RSTART, RLENGTH-1) "\t" (prov ? "provisional" : "core-or-shim"); prov=0; next }
/^[[:space:]]*$/ { prov=0 }
' /src/include/docling_pdf.h
```

## How to compare a later build with it

Make `new.abi` and `exports.txt` from the new build as above, then:

```sh
abidiff docs/api/abi/docling_pdf-0.1.abi new.abi       # exit 0: no ABI change
cut -f1 docs/api/abi/exports-0.1.txt | diff - exports.txt   # no output: the same exports
```

Compare two dumps, as here. `abidiff` with `--suppressions`, or a dump against the library file itself, does not
work with this record: libabigail 2.4 stops with an assertion, or reports every function as changed.

`abidiff` exits with 4 for an ABI change and with 12 for an incompatible one, and lists what changed. Between 0.x
minors such a change is allowed; write it in the release notes. Remake the record at each release whose header
changed.
