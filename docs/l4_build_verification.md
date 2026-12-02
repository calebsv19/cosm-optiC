# Shared-input and build verification

The Darwin development build binds the reviewed vendored snapshot in
`config/shared-inputs.json`. Module version labels alone are not input identity.
Make rejects unavailable or changed pinned files and selected shared directories
outside the reviewed root. Compiler graphs also reject an unreviewed provider of
a named shared module. An intentional shared update requires owner review and the
managed import workflow; changing a pin merely to bypass a refusal is not a fix.

Use a fresh, task-owned output root for qualification:

```sh
make BUILD_DIR_BASE=/tmp/optic-verification-build all
```

Do not use the legacy clean-based toolchain convenience targets against retained
build output. Preserve pre-existing outputs and supply a new fixture root for a
second headless test invocation; occupied preparation fixture roots refuse reuse.

Clang emits complete translation-unit dependencies, including external headers.
The build stages output publication, records Darwin linker-selected objects and
libraries, and binds compiler/tool identity, effective flags, build rules and
observed input contents. A failed compile or unavailable dependency graph leaves
the previous output intact. Generated prerequisites are not passed back as source
or link operands. Literal or late object families are enrolled through their
published dependency records before subsequent invalidation decisions.

The alternate route compiles C through the selected `FISICS_BIN` with its own
`--emit-deps-json` graph. Darwin Objective-C uses host Clang explicitly. Linking
also uses the named host Clang driver because the alternate driver does not expose
Darwin dependency tracing; every alternate C object remains compiled by fisiCs.
No C source silently falls back to Clang. Compiler, host-linker and source
identities remain separate in the records. Keep the compiler's process guard
intact and use serial compilation when it admits one active process.
The adapter applies an explicitly selected `--compat` mode after generic recipe
`-std` flags, preserving the selected compatibility behavior. The normalized
command is recorded with the dependency graph.

Focused publication tests accept a fresh root and an optional frozen compiler:

```sh
python3 tests/test_l4_dependency_publication.py --work-root /tmp/optic-l4-test
python3 tests/test_l4_dependency_publication.py \
  --work-root /tmp/optic-l4-alternate-test --fisics /path/to/qualified/fisics
```

These tests cover missing/malformed include metadata, preservation and corrected
retry, unreviewed shared-provider refusal, real multi-source dependency capture,
and native linker provenance. They do not replace full application, native,
sanitizer, headless, package or platform verification. Darwin build evidence does
not establish Linux qualification. Release, installation and worker activation
remain separate from this source-level workflow.
