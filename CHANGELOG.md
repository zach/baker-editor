# Changelog

baker-editor's releases, newest first. A release's version is the Baker release it builds
against; before 1.0.0, a release may change settings, commands and the server's protocol
extensions. Nothing is published to an extension registry yet (`dev/next-plan.md`, D6): a
release is a tag, built from source as the README says.

## 0.10.0 - 2026-12-09

The first release. It builds against Baker 0.10.0 (`zach/baker` `v0.10.0`) through Baker's
public headers and `baker::tools`, and opens each of Baker's stacks (baker-dev 0a4cbde) with
no error, warning or note.

- **A language server, `baker-lsp`,** for the `.dta` files of a project with a
  `baker-project.dta` at or above them, reading the project, its layers and the game's
  reference as the game does.
- **Diagnostics** from Baker's own load and `check`: load errors to the column; calls against
  the game's functions, its types' methods and the one-way rule; shapes; the game's tweaks;
  the messages a `{class}` declares it handles (`(@handles ...)`, counting what the game's
  C++ sends); and the forms before Baker 0.7.0, with quick fixes that make Baker's own
  migration. A project's scenarios and objectives are checked beside its layers.
- **Hover** shows a value's path, the shape field and `#shape` that govern it, its metadata,
  the game's tweak, and every layer that sets it with the one that wins; on a command, the
  function's signatures and doc from the reference. **Completion** offers keys, values,
  macros, functions, `@` metadata words, shape types, list counts and conditions where each
  can be written.
- **Navigation:** go-to-definition across layers, macros and functions; outline, folding,
  references and rename.
- **Formatting** as Baker writes the file, by the project's `(format ...)`.
- **Highlighting** by semantic tokens, a TextMate grammar (`vscode/`) and a tree-sitter
  grammar (`tree-sitter-baker/`, set up by hand in Neovim, Helix and Zed).
- **Rows keyed by a path** (`(/a.b.c v)`): completion of keys, and code actions between a
  row and the nested form, each checked to leave the tree as it was.
- **Which layer wins, in the text:** inlay hints on layer rows, conditional layers
  (`(when ...)`) and list counts; code lenses on the project file; quick fixes for stale
  `(@was ...)` pins and the layer verbs.
- **Infix braces** (`{0.3 <= $value <= 0.7}`): quick fixes for a missing operator and a
  chain, and rewrites between the infix and prefix spellings.
- **Views:** the merged stack, and what a layer changes.
- **Scenarios as tests,** in the editor's test view, run on the unsaved text.
- **Live values** from a running game's console: hover's live table, Evaluate, Try a value,
  Write it back and Revert, following the game's config epoch.
- **A VS Code extension** (`vscode/`, a `.vsix` built by hand) that starts the server, with
  unit tests and integration tests run in VSCodium in CI.

The README's "Limits of this pass" lists what this release does not do, and its measurements
section what each Baker release cost or saved on a 2 MB stack.
