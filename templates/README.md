# Code-generation templates

The fixed text of every generated file lives here, not in C++ code, so the
wording of generated code and comments can be read and changed in one place.
They are compiled into `gbe.exe` (see `cmake/embed_templates.cmake`); rebuild
the tools after editing them, then update the golden files (the sample's
`generated/` folder) on purpose.

Rules (implemented in `core/codegen/src/template.cpp`):

- `{{name}}` is replaced by a value computed from the project. Unknown names are
  an engine bug and stop generation.
- A line that contains only a placeholder whose value is empty is removed
  entirely (used for optional blocks).
- Consecutive lines starting with `//~ ` (after indentation) form one comment
  paragraph: they are joined and word-wrapped to 80 columns as `// ` lines. Write
  them as one long line; the wrapping adapts to the length of names.
- No logic, loops or conditions: those are in the emitter (`emit.cpp`), which
  renders block templates once per object/asset and joins them.

Everything here is plain deterministic text: no dates, paths, user names or AI.

| Folder | Used for |
|---|---|
| `codegen/` | files in a project's `generated/` folder (rewritten every build) |
| `scaffold/` | files `gbe new` creates once (`Makefile`, `main.cpp`, ...), then owned by the user |
