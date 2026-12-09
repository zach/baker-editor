# Baker in the editor

Editor support for [Baker](https://github.com/zach/baker) data files: a language server,
`baker-lsp`, that shows what Baker knows about the file you are editing. This is plan B of
Baker's integration plans.

| Step | What | Status |
|---|---|---|
| 1 | The project file (in Baker) | Done in Baker; the server reads it |
| 2 | Diagnostics | First pass: below |
| 3 | Hover and completion | First pass: below |
| 4 | Go-to-definition | First pass: below |
| 5 | Live values from a running game | First pass: below |
| 6 | tree-sitter grammar | First pass: `tree-sitter-baker/` (registries not submitted) |
| - | VS Code extension | First pass: below |

Plan C (`dev/features-plan.md`), one step at a time: outline and rename, which layer wins in
the text, evaluating in the running game, the merged stack, value hints, and scenarios as
tests are done (first passes, below).

Plan D (`dev/next-plan.md`) is next: running the extension inside VS Code in CI, the game's
tweaks checked by Baker, method calls and game types, live values that follow the game,
scenarios run on unsaved text, and publishing the extension and the grammar.

## The VS Code extension

`vscode/` is the extension: a TextMate grammar for highlighting, and a client that starts
`baker-lsp`. A `.dta` file is Baker's when a `baker-project.dta` is at or above it (`.dta` is
also another format's extension, which the extension leaves alone): the extension activates
in a workspace that holds one and gives such files the language `baker`.

```sh
cmake --build build                                 # the server
cd vscode && npm ci && npm run compile && npm test  # the extension, and its grammar's tests
npm run bundle-server -- ../build/server            # copy baker-lsp into the extension
npx vsce package --no-dependencies                  # baker-0.10.0.vsix
code --install-extension baker-0.10.0.vsix
```

Settings: `baker.server.path` (default: the bundled server, else `baker-lsp` on the PATH),
`baker.server.args`, `baker.console.port`, and `baker.live.inlays` (live values as inlay
hints, off by default). A rebuilt reference or an edited project file on disk is read
again; **Baker: Restart the language server** restarts it.

The extension's unit tests (`npm test`) tokenize Baker text with the grammar, check which
files it calls Baker's, and read views' and scenarios' results. Its integration tests run it
inside the editor (`@vscode/test-electron`) on a copy of the server's test project, through
the provider commands the editor itself uses: diagnostics, hover, completion, definition,
rename, inlay hints and the faded shadowed value, highlighting, the color picker, the merged
and layer views, and the test view against a fake game binary. CI runs them in VSCodium 1.90.2; locally:

```sh
cmake --build build                                   # the server
cd vscode && npm ci && npm run compile
VSCODE_EXECUTABLE=/path/to/codium xvfb-run -a npm run integration   # or no VSCODE_EXECUTABLE:
                                                                    # VS Code 1.90.2 is downloaded
```

They pass in about 4 seconds once the editor is up.

### A manual pass

What CI cannot see, done once per round by a person, on Windows, with Baker's stacks:

1. Install the `.vsix`, open baker-dev's `stacks/`: every game's files are Baker's, highlighted,
   and checked; a syntax error shows within about 200 ms of the keystroke.
2. In Duel's `default.dta`: hover a fighter's `health` and a move's `button`; complete `(button `;
   rename a macro; fold and outline the file.
3. Write a `local.dta` override: both lines show the hint, and the shadowed value is faded.
4. Open the 2 MB Duel (a copy grown as in the measurements): typing, hover, outline and inlay
   hints still feel immediate.
5. **Baker: Show the merged stack** and **Show what a layer changes** from the project file's
   code lenses; definition from a line of each.
6. With `stacks_duel --console-write` running: hover's **Live** table; Evaluate
   (Ctrl+Enter) on a command; Try a value, Write it back, Revert another.
7. Set `baker.sim.tool` to the stacks' binaries (`.../stacks_${project}.exe`): the test view
   lists Duel's scenarios, runs them, and a broken value fails one with its objective marked.

Findings go in this section, fixed or recorded.

## Diagnostics

On every change (150 ms after the last keystroke), the server reads the project file and loads
its layers as the game would, with the text of open editors in place of the files on disk
(the project file's too), and reports:

- **the project file's errors:** an unknown key, a malformed layer, a layer whose file is
  missing (at the entry that names it);
- **load errors:** syntax, directives, includes, located to the column. A layer that does not
  read does not stop the layers above it from being checked;
- **calls:** a call with the wrong number of arguments for every overload, or a literal
  argument of the wrong type (a game type's too, by the values the reference gives it), in the
  data and in `#autorun` commands, checked against the game's functions as its reference
  describes them; a call to a function nothing defines (not a stub) is an error, a likely
  typo. A call on an object the game names is held to its type's methods and its bases'
  (`Context::declare_type`, `declare_object`): `{scheduler dely_task 2 ...}` is an error;
- **the one-way rule:** a harder pack calling a softer pack's script function (a warning);
- **shapes:** a value of the wrong type or out of range (an error), a field no shape declares
  (information, once for its shape, at its first record, saying how many more records have
  it: Baker 0.9.0);
- **messages:** a `{class}` that declares it handles a message nothing sends, `(@handles
  zap)`, or handles one it does not declare (Baker 0.10.0, warnings). The messages the game's
  C++ sends, the reference's `messages` (`baker.reference/1.7`), are declared to the check
  (`Context::sends`), and so is the typed message each method answers, so `(@handles
  on_need_critical)` in Hearth is not reported. Hover on `@handles` says what it does.

The files of the project's `(scenarios ...)` and `(objectives ...)`, open or not, and any
other open `.dta` file of the project that its layers do not read, are read on their own and
checked beside them, as a game's `check` command checks its scenarios.

**The forms before Baker 0.7.0** are warnings in every file the project reads, open or not,
where Baker's migrations would rewrite them (`tools::migrate_text`, Baker 0.8.0, note 0027): a
first `(pack ...)`, an `(origin "...")`, a top-level `(shapes ...)`, `#define NAME (body)`,
and a metadata word without its `@` (after a value, in a shape, in a `{func}`), each worded
as Baker's `check` words it and naming the migration: `(range ...) after a value is
metadata; write (@range ...) (baker_migrate --only metadata rewrites it)`. Such a file reads,
but its old forms are data now (`(range 0 10)` beside a value is a field). Two quick fixes
make Baker's own rewrite: **Migrate this form** and **Migrate the whole file**; a form the
migration leaves to a person (`(limits (min 0) (step 0.5))`, all value under both rules) is a
warning with no fix. For a whole project, `baker_migrate --write $(git ls-files '*.dta')`
(`--check` for CI). Each file is scanned when its text changes, not at every check: on the
2 MB Duel, the first check took 140 to 158 ms against 131 to 172 ms before, and later ones
69 to 85 ms (one of 113 ms) against 69 to 92 ms, RelWithDebInfo build (GCC), three runs each.
None of Baker's stacks at 0.8.0 has an old form.

Problems Baker locates by line alone (shape and call errors) underline the array the error's
path or message names on that line, else the line's first token. Columns are converted to
UTF-16 for LSP.

## Hover and completion

**Hover** on a value or an array's name shows its path, the shape field that governs it (type,
range, step, kind, `@desc` and `@note`, and a link to its `#shape`), the `#shape` that governs
the array itself, as a link (`governed by #shape fighter (duel_core.dta:8)`), the metadata written
beside the value in the data (`(buffer 5 (@range 1 20) (@desc ...))`), the game's tweak at its
path (its type, code default, range, whether the data sets it, and whether it is dev only), and
every layer that contributes to it from the files, with its value, file and line, and which
one wins (`Config::explain`). On a command's head it shows the function's signatures and doc
from the game's reference (for a special form, its whole call as the reference writes it,
`{config.get path}` or `{class Name (method ($params...) body...)...}`, Baker 0.9.0's
`baker.reference/1.6`; the reference documents every `config.*` command); on a macro or a
script function, where it is defined; on an
object the game names, its type and methods, and on a method of a call on it (`{scheduler
delay_task ...}`), its signatures and doc, from the reference's `types`. A brace written infix,
`{2 <= $value <= 10}` (Baker 0.7.0), calls its operator, as Baker reads it
(`TextBracket::infix`): hover on either `<=` shows `<=`'s signatures (in Cube's objectives),
an operand is never taken for the call, and rename and references see the operator as the
call, not the first operand. Baker's errors for a malformed brace have quick fixes: "infix {...}
needs '<=' between every two operands" puts it there, `{0.3 <= $value 0.7}` to `{0.3 <= $value
<= 0.7}`; "mixed operators" in a chain of comparisons nests each pair under `and`, as Baker's
docs say, `{0 < $value <= 10}` to `{and {0 < $value} {$value <= 10}}` (mixed arithmetic has no
fix: which applies first is the author's). Which brace is malformed, and that a fix reads, is
Baker's own reader's word (`read_structure`) on the brace's text. A call that can be written both ways has
"Write infix" (`{<= 2 $value 10}` to `{2 <= $value <= 10}`) or "Write prefix", each offered only
where Baker reads the result as that spelling, with no error: not `{+ a b}`, whose infix
`{a + b}` would call `a`. Data an older build reads, such as a live-ops overlay for a game
already shipped, stays prefix: Baker before 0.7.0 reads `{2 <= $value <= 10}` as a call of 2.
In Ledger's and Wayfarer's objectives, hover on `<=` and `>=` shows their signatures. On a metadata or shape
word (`@range`, `@keyed`, ...) it shows what the word takes and does, and that a word Baker
does not know (`@rnage`) is one `check` warns of; in a `#shape`, on a type (`int`, `list`,
`key_of`), what it holds; on a shape's name (a field's type, a table in `(key_of ...)`,
`#shape.NAME`), the shape: where it is declared, what it governs, and its fields.

**Completion** offers, where the cursor is:

- naming an array (after `(`): the fields of the shape that governs the enclosing array,
  such as a fighter's in `(fighters (kestrel (`, and the game's tweaks there. Choosing one
  writes a value after it, to change: the value the stack has there now (overriding
  `(health` in `local.dta` writes `(health 1000`), else the tweak's code default, else the
  middle of its range, else its type's zero;
- naming a command (after `{`): the game's functions with their signatures, the data's
  script functions, and the objects the game names; after an object (`{scheduler `), its
  type's methods and its bases', with their signatures;
- a symbol field's value: the symbols its shape field or tweak allows, `(@one_of ...)`, in the
  order declared (in Duel, `(button ` offers `light heavy kick special`, and `check` reports
  `(button lite)`); for a field with no list, the values the project's files give it, most
  used first; then the data's macros. In `(requires ...)`, the packs. Choosing a field with
  a list and no value yet offers the list as a choice;
- metadata, after a value or a field (`(health 100 `, or `(health 100 (@`): Baker's words with
  their `@`, `@range @step @kind @desc @note @one_of @group @was`, and a record's identity,
  `@id @aka` (Baker 0.8.0), each writing its arguments as a snippet to fill in (`(@range 0
  1)`);
- in a `#shape`: beside its fields, the shape's words (`@at @keyed @rule @desc @note`, and
  `@view @cxx_name` for a C++ view); after a field's name, the types and the project's shapes
  (`int` ... `curve`, `(list T)`, `(key_of TABLE)`, `(asset KIND)`); after the type, the
  field's words (`@range` ... `@one_of @optional`, `@renamed_from`, `@view @cxx
  @cxx_name`, and `@whole`, a field the layers replace whole: Baker 0.10.0); after a
  rule's expression, `@warn`; in `(list `, the element types, and after them the counts the
  stack's lists of that field hold, most used first, and the range they span (on Duel, with
  `hitbox` made `(list float `, `4`); in `(key_of `, the keyed
  tables, by the last tag of each keyed shape's `(@at ...)`. In Duel's `duel_core.dta`,
  `(health int ` offers `@range` and the rest.

**Colors:** a swatch, and VS Code's color picker, on every value Baker calls a color: `(@kind
color)`, or 3 or 4 numbers ranged 0 to 1 with no kind, such as `(tint 0.9 0.5 0.2 (@range 0
1))`. Picking a color rewrites the numbers in place, at most three decimals each.

**The game's tweaks** are checked by Baker, as the game's own `check` checks them
(`check_tweaks`, Baker 0.3.0): the server makes each tweak of the reference again, with its
type, default and metadata, and holds the stack to them. A value its tweak cannot take (the
wrong type, outside its range or `one_of`) is an error; a key beside a group's tweaks that no
tweak reads, as a misspelling looks, is a warning. In Duel, `(buffer 50)` and a stray
`(hit_paws 3)` under `(duel ...)` show as `stacks_duel check` reports them, on the same lines. In Cube,
`(color 0.9 0.5)` for its three-float `color` is an error.
A tweak of a type of the game's own (`vec2`) is made from the value types the reference gives
it (`DescribedTweaks`, Baker 0.4.0). For a tweak Baker cannot describe, and for a range
written beside a value no tweak reads, a value outside its range is a warning: only the
running game refuses it. A shape's range is `check`'s error. Since Baker 0.10.0 a tweak registry binds one
live Config, and each check makes a Config beside the one the server keeps, so the check's
Config binds none (`ConfigOptions::tweaks = nullptr`) and the reference's tweaks hold the
merged tree by their own registry.

**Go-to-definition** jumps from:

- a value or an array's name to every other layer that sets it: from `local.dta`'s override
  to the `default.dta` line it shadows, and back;
- a macro, a script function or a pack (in `(requires ...)`) to where it is defined;
- a shape's name to its `#shape`: a field's type or a list's element type (`(twin unit)`,
  `(list unit)`), a table in `(key_of units)` (to the keyed shape at `units`), or
  `explain`'s `#shape.unit.health`;
- a file `#include`, `#require` or `#merge` names, or a path in the project file (a layer's
  file, the reference), to that file.

**List counts** (Baker 0.7.0): a field's type names its count as the shape writes it, `(list
float 3)` or `(list symbol 1 4)`, in hover, completion and the outline; each value of a counted
field has an inlay hint after it, how many it holds of how many, `2 of 3` or `2 of 1 to 4`,
the hint's tooltip saying when it is outside the count (which `check` reports). A stack whose
shapes count no list pays nothing for them: on the 2 MB Duel, a screen's inlay hints answer in
1.8 to 3.2 ms, against 2.5 to 3.8 ms before; with `hitbox` counted, 2.4 to 2.6 ms for 15
hints, the first after an edit 31 to 38 ms, which reads the file (RelWithDebInfo build, GCC,
three runs of ten).

## Outline, folding, references and rename

- **Outline:** the file's tagged arrays as a tree, named by tag (`fighters > kestrel > moves >
  jab`), with leaves as fields showing their values, and macros and script functions; each
  `#shape` with its fields and their types (`fighter > health int`), and the `#pack`.
  Metadata, `(@range 0 10)`, is not listed, and a value with metadata is still a leaf. Past
  5,000 symbols, the outline leaves out leaf fields, then stops (as VS Code's YAML server
  caps its outline).
- **Folding:** every bracket and block comment over more than one line.
- **References:** every use of a macro, a script function, a pack in `(requires ...)`, or a
  shape field (each array the shape governs that has it, and its declaration), across the
  project's files and open buffers. In Duel, `startup` has six: five moves and the shape.
- **Rename:** the same set as one edit. Renaming a field renames its declaration too, but not
  the game's C++, which reads it by name: rename a field only with the code. The game's own
  functions are not renamable.

All four read each file's structure from its text with Baker's own lexer
(`baker::read_structure`), so they work on text that does not parse, and know Baker's syntax
as the parser does. An open file's structure is read once per edit and shared by every
request on that text.

## Formatting

**Format Document** and **Format Selection** lay a file out as Baker writes it
(`baker::tools::format_text`): a form on one line if it fits the width at its indent, else one
item a line; every token, comment and directive kept as written; aligned runs kept aligned;
one blank line where any was written. The layout is the project file's `(format (indent N)
(width N))`, else Baker's own, three spaces and 100 columns (since Baker 0.7.0; it was two
and 80); the editor's own tab size is not used. A file that does not read is left as it is.
On Duel, the result is byte for byte what the game's own `format` command writes; on every
stack file, formatting a second time changes nothing and keeps every token and comment.

Formatting the 2 MB Duel takes Baker about 100 ms; past 1,000 edits the server answers one
edit of the whole text (112,020 edits were a 12 MB reply, 439 ms to build), which VS Code
narrows to the lines that changed: 117 to 143 ms for the request.

## Highlighting

The grammar colors Baker text by its shape; the server adds what a name is (semantic tokens,
full and by range, from the open file's kept read):

| Token | Type | Modifiers |
|---|---|---|
| `#include`, `#autorun`, ... | keyword | |
| `$n` | variable | |
| `[SPEEDY 9]`'s name; a use of it | macro | declaration; none |
| `{func game.twice ...}`'s name; a call of it | function | declaration; none |
| a call of the game's function, `{duel.reset}`; each operator of an infix brace | function | defaultLibrary |
| a named object and its method, `{clock thread_task ...}` | variable, method | defaultLibrary |
| an array the game reads as a tweak, `(buffer 5)` | property | tweak |
| an array a higher layer overrides | property | shadowed |
| metadata's tag, `(@range 0 10)` | decorator | |

Strings, numbers and plain symbols are left to the grammar, which colors them the same: on
a large file they are nearly all its tokens. The extension maps `tweak` and `shadowed` to
scopes (`variable.other.property.tweak.baker`, `comment.shadowed.baker`) that a theme can
color, and `decorator` to the grammar's own scope for an `@` tag
(`storage.type.annotation.baker`; tree-sitter's `@attribute`). Other editors get the same
tokens from the server; tree-sitter still colors them where no server runs. On the 2 MB Duel, the tokens answer in 25 to 28 ms after an edit, the
file's read included (the same read the outline, folds and colors use).

## Rows keyed by a path

A row, `(/fighters.kestrel.health 1100)`, is the nested form it stands for (Baker 0.7.0): the
server reads its key segment by segment, as Baker reads it, so everything that works on a
value works on a row. Hover on a segment shows that array's path, shape and layers
(`health` in the row above shows the same table as `(health ...)` written nested; `kestrel`
shows `fighters/kestrel` and its shape); the layer hints sit at the end of the row, and a
value a row overrides is faded where it is written; a problem Baker locates by its line
underlines the row's key; colors, live values ("Try this value" sends the row's path) and
go-to-definition work on its value. References and rename of a shape field find it in rows'
keys too, segment by segment: renaming `health` renames it in `(/units.knight.health 50)`. In a
key, a new name with `.` or `/` in it is quoted (`'top.speed'`), and one with a space is
refused, since a key holds none. A key that does not read (an empty segment, an element's)
names no path.

**Completion** of a key, after `(/` and after each `.` or `/`, offers the keys the merged stack
has at the segments written so far, each with its value, and the fields of the shape that
governs them: in Duel, `(/fighters.kestrel.moves.` offers `heavy jab low_kick palm
side_kick`. A key that needs quoting is written quoted. `/` and `.` are completion triggers,
so the list opens as the key is typed.

**Highlighting:** a key's segments are colored as tags and its separators apart, in the
TextMate grammar (`punctuation.separator.key.baker`) and tree-sitter's (a `row_key` of
`key_segment`s and `key_separator`s); a segment the game reads as a tweak, or one a higher
layer overrides, gets the `tweak` or `shadowed` token as the nested tag would. The
**outline** names a row by its whole key, `/fighters.kestrel.health`, with its value as
detail; go-to-definition on a segment goes where that key is set in the other layers.

**Code actions:** "Write as a row" on a value below the top level (with its metadata) takes it
out of its arrays and writes it as a row after the top-level form that held it; "Write
nested" on a row writes it into the form the file already has for the longest prefix of its
key, as that form's last child, as Baker folds it, or in its place when there is none. A new
top-level form is laid out by the project's `(format ...)`; a form a person laid out is only
cut or added to. Neither is offered for what cannot be written (a key segment with a space,
a comment in the value, a key the file writes already). Each edit is made when it is chosen
(`codeAction/resolve`), and only if Baker reads the file to the same tree after it, read as
the project reads it (its pack levels, include directories and defines): the same values at
the same paths, though a key may move among its siblings, as a merge by tag does not see. If
not, nothing changes and a message says why. A layer that uses a macro another layer defines
does not read on its own, so it is not rewritten. On Duel, `kestrel`'s `health` goes to a row
and back, the stack checking clean after each.

Measured on Duel grown to 2 MB, RelWithDebInfo build (GCC), at Baker 0.7.0, three runs of a
client that does not poll: choosing an action (resolving it: the rewrite, the layout and two
reads of the file by Baker) takes 159 to 240 ms. Offering them on a cursor move takes 1.2 to
2.6 ms, against 0.6 to 2.1 ms before (ten requests a run), except the first after an edit,
30 to 41 ms, which reads the file as the outline and highlighting read it, once for them all.

## Which layer wins, in the text

Where one layer overrides another's value, both lines say so, as inlay hints at the end of
the value's array (`Config::layer_effect`, for each layer above the bottom one):

```
default.dta    (health 1000) ← local.dta:2 (1200)       ; faded: a higher layer overrides it
local.dta      (health 1200) over default.dta:18 (1000)
```

The overridden value is also a hint-level diagnostic, `shadowed`, tagged *unnecessary*, so
the editor fades it and a stale default reads as stale. Editing one layer refreshes the
hints in the other layers' open editors (`workspace/inlayHint/refresh`).

A row that changes the list below it, `#append` or `#drop` (Baker 0.7.0), is no override: its
hint shows the list below, the verb and what it makes, and the list below is not faded but
says what composes it:

```
default.dta    (items rope torch) composed by local.dta:3 (#append lamp)
local.dta      (items #append lamp) ← default.dta:12 (rope torch) #append lamp → (rope torch lamp)
```

What it makes is the stack's value when no layer above changes the list again; else the
hint leaves it out. Hover on the row says the same, and its table names the verb beside
`composes`; the merged view names each verb row after the value's source, and a layer's view
writes it as Baker's `diff` does, `(rope torch) -> #append lamp`, with `stale` where a row's
`(@was ...)` pin is not the value below. A `#shape` in a layer above combines with the one
below, so it is not shown as an override either.

A list of records shows by its keys: on Duel, `(fighters (kestrel (moves #append (jab2 ...))))`
in `local.dta` shows `← default.dta:20 (jab low_kick side_kick heavy palm) #append jab2 →
(jab low_kick side_kick heavy palm jab2)`. Baker gives a row's values one node each, so
`(aim (0 0))` is one value and an appended record one operand, and under a verb the list it
changes, records included, with the row that wrote it (Baker 0.8.0, note 0028).

**Code actions on a layer's rows,** from what the last check says of each:

- a stale pin, which Baker warns of at the row, has a quick fix: **Update the pin to the value
  below**, `(reaction 26 (@was 28))` to `(@was 30)`;
- **Restate as a list** on a verb row writes the list it makes in its place, the row's
  top-level form laid out by the project's format;
- **Write as #append** on a value whose list extends the one below, `(spawns 3 4 6)` over `(3
  4)`, writes `(spawns #append 6)`;
- **Pin to the value below** on an override with no pin adds `(@was ...)` with the value below.

Each is made when chosen, and only if the project, checked with the edit in place, has no
error or warning it does not have now and merges to the same values, pins aside; else nothing
changes and a message says why. On Duel, the pin's quick fix and "Restate as a list" on the
row above each leave the project checking clean. Choosing one runs two checks of the project:
on Duel grown to 2 MB, RelWithDebInfo build (GCC), 310 to 391 ms (six choices); on Duel, 5 ms.
The three verbs are highlighted as directives in their slot, as `#remove` is.

While a file does not read, which is most of the time a person types in it, the hints and
faded values are those of the last check in which every layer read, carried to where their
lines are now by a line diff of the text that check read and the text in the editor. A hint
whose own line was edited is dropped until the file reads again, not guessed at. On the
2 MB Duel the diff takes about 1 ms.

With `--live-inlays` (`baker.live.inlays`) and a game answering, a value a live edit has
changed in the game shows it: `(health 1000) live 1234`. The server asks the game about
every value in the visible lines at once (at most 200), within the console's 50 ms; without
a game, or past the budget, nothing is shown. They follow the game: once a second the server
asks it whether its stack changed (its `{config.epoch}`; for a game before Baker 0.5.0, the
newest live edit in `{config.journal}`, which answers only what is newer), and has
the editor ask for the hints again when it did. In Duel, a value set from the game's own
console shows in the open file 0.5 to 1 second later, with no edit or scroll.

Each game in a workspace of several has its own console: the port its project file names,
`(console 4556)` (Baker's stacks name one each), else the one `baker.console.ports`
(`--console DIR=PORT`) gives the projects under a directory, such as `{"stacks/duel": 4556}`,
each relative to the workspace folder that holds it; else `baker.console.port`. The setting
wins over the project file.

## Conditional layers

A project file's layer may wait on a define, `(local "data/local.dta" optional (when
HANDHELD))` (Baker 0.7.0): while its condition does not hold, the game skips it as a disabled
layer. The project file says which: an inlay hint after each conditional layer, `in the stack`
or `skipped: its condition does not hold` (its tooltip naming the condition and the defines
that stand), and the layer's lens reads `Skipped: (when HANDHELD) does not hold`
(`Config::layer_enabled`, `layer_condition`). Both turn when `HANDHELD` is defined, by the
project's `(defines ...)`, the server's `--define`, or a file's `#define`. The merged stack,
and so hover, the hints and the views, leave a skipped layer out, as the game does. Completion
in `(when ` offers the defines a condition may name: those that stand, with who made them,
and those an `#ifdef` tests or another layer's condition names; and `not`, `and` and `or`.

## The merged stack, and what a layer changes

**Baker: Show the merged stack** opens, beside the editor, the stack as the game sees it
after every layer: `Config::root()`, one value a line, each followed by the layer and line it
comes from. It reads back through Baker into the same tree (every stack's does). An array
that fits on a line stays on one when all its values come from the same place.

```
(units
  (knight
    (health 50)  ; local data/local.dta:1
    (speed 2.5))  ; default data/default.dta:5
  (archer (health 60) (speed 3)))  ; default data/default.dta:6
```

**Baker: Show what a layer changes** lists every path a layer sets, with the value below it,
as a game's `diff --layer` prints it (`Config::layer_effect`); for `agent.dta`, what a person
reviews before promoting an agent's work. On Duel with an agent layer, the view and
`stacks_duel diff --layer agent` print the same lines. In the project file, a code lens on
each layer opens its view, and one on `(layers` the merged stack.

Go-to-definition from any line of either view jumps to where its value is written. A view
is the stack as it was when opened; open it again after an edit. The server answers the
custom requests `baker/merged`, `baker/layerEffect` (`{uri, layer}`) and `baker/layers`
with `{text, sources}`, for other editors to show the same way.

## Scenarios as tests

Each project's scenarios are tests in VS Code's test view: the project file's `(scenarios
...)` and `(objectives ...)` (Baker's host kit), listed by the server (`baker/scenarios`), each
with a run button on the line that declares it. A run starts the game's own binary, `sim
--baker-scenario NAME... --baker-json` (the kit's flags since Baker 0.6.0; a game built on an
earlier Baker takes `--scenario` and `--json`, and is not run correctly), in the project's
directory, and reads its `baker.sim/1`:

- a scenario passes when every run and every median it is judged by passed; one that failed
  lists each objective that failed, with its value, linked to where the objective is
  declared;
- the extension hands the results to the server (`baker/simResults`), which shows each
  failure as an error on the objective's name and on the scenario's, and a failed command
  where it is written, until that scenario runs again or its file is edited.

A project, scenario or objective file made or deleted on disk lists the scenarios again.

The binary is the project file's `(tool "build/bin/my_game")`, else the setting
`baker.sim.tool`, relative to the project's directory, where `${project}` is the directory's
name: Baker's stacks build theirs outside the project, so
`/path/to/build-stacks/bin/stacks_${project}` runs each stack's own.

The game reads the files on disk. When a file of the project has unsaved changes, a run asks
first: **Save and Run**, or **Run the Saved Files**. `baker.sim.save` makes the answer stick
(`always` saves, `never` runs the saved files); a run without them says in its output which
files it did not see.

In Duel, all eight scenarios (in `sim/cpu.dta` and `sim/frames.dta`) run in 137 ms and pass.
A jab doing 400 damage fails three: `frame_data` with `duel.combo_ceiling failed ... value
2000 (No combo does more than 35% of a fighter's health)`, on `(objective duel.combo_ceiling`
and on `(scenario frame_data`, and two of the CPU's win rates by their medians.

`tools/lsp_client.py --sim FILE TOOL` does the same from a shell.

## Live values

While a game answers on its loopback console (`--console-port`, default 4555; the stacks'
games serve it), hover also shows the running game's layer chain for the value
(`{config.explain path}`), headed **Live**, with any value tuned in the game (`scratch`) on
top. The file chain stays headed *from the files*; without a game, nothing says live. A
game whose files are not the project's is not taken for its live value.

Every request to the console waits at most 50 ms, and while no game answers, connecting is
tried at most once a second, so hover never waits on a game that is not there.

When the game's winning value is a live edit, and the game binds `config.write_back`, the code
action **Write the live value here** asks the game to write it back to the line it came from:
the game's own write-back, so the edit is Baker's one-line diff. The stacks' games bind it
when started with `--console-write`:

```sh
build-stacks/bin/stacks_duel --headless --console-write   # from stacks/duel
python3 stacks/tools/console.py "{config.set fighters.kestrel.health 1234}"
# hover on (health 1000) in default.dta: Live shows scratch 1234 winning;
# "Write the live value here" leaves `(health 1234)` on that line, one line changed
```

### Evaluating in the game

With the project's game answering, two more code actions:

- **Evaluate in the game**, on a `{command}` (in a scenario, an `#autorun`, anywhere): sends
  the innermost command around the cursor to the console and shows the reply after it, as an
  inlay hint (`⇒ 42`, the first line; the whole reply in its tooltip), until the next edit of
  that file. An error shows as `✗ message`, and as a message with its script stack. In VS
  Code it is also **Baker: Evaluate in the game**, on Ctrl+Enter (Cmd+Enter).
- **Try this value in the game**, on a value such as `(health 1200)`: sends
  `{config.set fighters/kestrel/health 1200}`, without saving, so the game shows it at once.
  Hover then shows `scratch 1200` winning, and **Write the live value here** keeps it.
  Saving the file is still yours to do (**Baker: Try this value in the game** in VS Code).

A value with metadata after it, `(health 1200 (@range 1 9999) (@note "..."))`, is a value to
all of these, as it is to Baker: **Try** sends `1200` alone, the live inlay shows beside it,
and the cursor in its metadata stands for the value (its live hover, write-back and revert).
Before plan F1, metadata made it an array of arrays, and none of them was offered.

Neither is offered without a game, or with another project's: the server asks the game,
once per connection, where one of the project's values comes from. An evaluation may take
up to 2 s, as a person asked for it; everything else keeps the 50 ms.

**Revert the live edit**, on a value the game has a live edit for: `{config.clear_scratch
path}` drops the edit, and the value is the files' again. Offered when the game binds
`config.clear_scratch` (Baker 0.6.0's development builds do, and earlier ones named it
`config.clear`; the server checks, once per connection, by clearing a path no game has). On Duel, trying `(health 1200)` then reverting leaves hover
on `default 1000` and nothing unsaved in the game.

On Duel with the game running: evaluating `{duel.frame_table}` in a scenario shows the
table's header after it; `{duel.p1 nobody}` shows `✗ no pilot nobody: ...`; trying
`(health 1200)` on kestrel's `(health 1000)` line and writing it back leaves
`default.dta` with that one line changed.

All three of hover, completion and definition read the cursor's place from the text, not a parse, so they work on text being typed,
and they answer from the last check of the whole stack: while the file being edited does not
read, they keep the last check in which every layer read.

### Running it

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

Each open file is checked in its project: the nearest `baker-project.dta` at or above it.
A workspace can hold several games (Baker's `stacks/` holds seven); each is checked with its
own layers and reference. `--project FILE` names one project instead, and `--skip local`
leaves a layer out. A game without a project file can give the same setup as arguments
(`--layer NAME=FILE`, `--optional-layer`, `--pack-levels`, `--include`, `--define`).

The game's reference JSON (`write_reference_json`, which the game writes in its build) tells
the server the game's functions and the objects it names. A project file names it with
`(reference "build/reference.json")`; `--reference FILE` gives one for every project the
server checks. Without one, calls are not checked and undefined calls are not reported.
Baker's stacks write theirs at build time (`stacks/<game>/build/reference.json`) and name it,
so after a build of the stacks, opening `stacks/` checks every game with no flags.

```sh
build/server/baker-lsp                                   # projects and references found
build/server/baker-lsp --reference build/reference.json  # a game whose project names none
```

`baker-lsp --help` lists the options. `tools/lsp_client.py` drives the server from a shell: it
opens files, applies an edit, and prints the diagnostics.

```sh
tools/lsp_client.py --replace data/default.dta "(health 1000)" "(health 0)" -- build/server/baker-lsp
```

`tools/typing_bench.py FILE -- baker-lsp ARGS` types into a file through the server as VS
Code would, and prints each completion's time from its keystroke and when the diagnostics
settled (*Measurements*).

### While a person types

The editor sends each edit as the change alone (incremental sync). Messages are taken in as
they arrive and answered in the order that keeps a person waiting least: edits, completion,
hover and definition first, in order, from the last stack every layer read (they do not wait
for the check an edit makes due); a file's views (outline, folds, highlighting, colors, inlay
hints, lenses) after them, each answered *content modified* if an edit of its file came
after it, as LSP provides, and a `$/cancelRequest` answers its request at once. The check
runs 150 ms after the last edit, before any views still waiting. References, rename and the
merged views still check first: they act on the whole project.

### Limits of this pass

- A parameter of a type of the game's own takes any value when the reference does not say
  what its values are (one written before `baker.reference/1.2`).
- A tweak Baker cannot make from its description (one from a reference written before
  `baker.tweaks/1.5` whose list says nothing of its elements) is not checked, beyond its
  range. Since Baker 0.6.0 the reference says what a list's elements are, and lists are
  checked as the game checks them, a list of the game's own type (`vec2`) too.
- A symbol field with no `(@one_of ...)` is completed from use: the first use of a value is not
  offered, and a typo used twice is.
- A color's components are taken as 0 to 1, as Baker's color rule has them.
- Other editors: point an LSP client at the binary, language id `baker`;
  `tree-sitter-baker/` highlights for Neovim, Helix and Zed, set up by hand for now.

### Measurements

Linux, Release build (Clang), the server's own timer around one check, at Baker 2b38a4d:

| Data | Check |
|---|---|
| Hearth, the largest stack (about 10 KB) | 0.4 ms (2–3 ms in a GCC Debug build) |
| Duel grown to 2 MB (1,776 fighters) | 100–120 ms clean, the first run 326 ms (cold); 49–54 ms when a syntax error stops the load |

The outline of the 2 MB file: 26 to 31 ms to build (52 ms the first time), 7 to 8 ms for its
folds; the request, capped at 5,000 symbols, answers in 82 to 120 ms as the shell client times
it (which polls every 20 ms). Built uncapped, its 112,025 symbols took 1.5 s to send. The
stacks' files, about 10 KB, take under a millisecond.

Plan F1's outline (shapes, metadata left out), RelWithDebInfo build (GCC), at Baker 0.7.0, on
Duel grown to 2 MB (1,773 fighters), ten requests a run timed by a client that does not poll:
52 to 117 ms, against 54 to 103 ms for the outline before it (three runs each); the first
request of each run is the slowest (101 to 117 ms both ways). No change beyond the noise.
Telling a value's metadata from its children as the file is read (live values with metadata)
adds a pass over the brackets; with an edit before each request, so that each reads the 2 MB
file again: 89 to 155 ms, against 92 to 133 ms before it (three runs each), noise again.

Finding the cursor's place scans the file's text up to the cursor: about 5 ms at the end of
the 2 MB file, before `explain`.

Baker's lexer in place of the server's own (note 0021), RelWithDebInfo build (Clang), at Baker
0.5.0, on the 2 MB Duel, against the previous commit built the same way (three runs each):

| | Before | After |
|---|---|---|
| The file's structure, read whole | 15–18 ms | 29–30 ms; Baker's read alone 19–26 ms |
| The cursor's place at the end of the file | 8 ms | 20 ms, then under 0.1 ms from the kept read |
| Outline, folds and colors after an edit (20 edits) | 87–102 ms | 85–94 ms |
| A completion near the end of the file | 9.5–10 ms | 20 ms, then 2.5 ms from the kept read |

Baker's read is slower than the server's lexer was. A request no longer reads the file
itself: an open file's structure is read once per edit and kept, and every request on that
text (outline, folds, colors, lenses, inlays, hover, completion, definition, references,
rename) works from it, the cursor's place found in it by binary search. So the requests after
an edit cost no more than they did, and a completion costs a quarter of what it did. With
the scan reading the text itself, a completion at the end of the 2 MB file had taken 20 ms,
twice the old lexer's 10 ms. Both reads give the same brackets, tokens and cursor as the server's lexer on every
`.dta` file of the stacks, the test project and the 2 MB file (2,000 cursor places in it).

At Baker fb613b4 and before, the same 2 MB check took 110–160 ms clean and 50–60 ms with a
syntax error (one run each of three to six).

A syntax error in the stacks shows about 155 ms after the keystroke, within the plan's 200 ms.

The game's tweaks (D2), Release build (Clang), at Baker 0.3.0, on the 2 MB Duel:
`check_tweaks` over Duel's eight tweaks takes 0.01 ms of a check, and the server's remaining
range rule 3.7–4.2 ms (five runs; 2.6–3.0 ms at C5, on Baker 0.2.0).

Value hints (C5), Release build (Clang), on the 2 MB Duel: the range warnings take 2.6–3.0 ms
of each check; completing `(button ` (which reads every file of the project for the values in
use) answers in 20–42 ms as the shell client times it, and the file's colors 41 ms after it.
The check itself is unchanged: 108–170 ms against 109–144 ms at the previous commit (six
runs each, two checks a run).

The merged view (C4), Release build (Clang), at Baker 0.2.0: Duel's in 0.3 ms; the 2 MB
Duel's (5.7 MB of view, 99,623 lines with a source) in 186–196 ms, and 554–602 ms from the
request to the shell client holding the decoded reply, within the plan's second. The first
version took 827–883 ms for the view alone: it printed each array again to see whether it
fit on a line, and made every file name canonical once per line.

Which layer wins (C2), Release build (Clang), against the previous commit built the same way:

| | Before | After |
|---|---|---|
| Check of the 2 MB Duel with a three-value `local.dta` (six runs, two checks each) | 157–207 ms | 150–216 ms |
| Inlay hints for a screen of the 2 MB file, top and bottom | - | 20–21 ms, the shell client's polling floor |
| Live inlays: 113 values of Duel's `default.dta`, one batch to the game | - | 18–22 ms, about one frame |

The check is no slower: only the layers above the bottom one are asked for their effect
(0.02 ms for a small `local.dta`), and the bottom layer's hints come from what they
override; asking the 2 MB bottom layer itself would cost about 100 ms. These checks are
slower than the table above's 100–120 ms on this machine today, before and after alike.

The kept stack (note 0024), RelWithDebInfo build (Clang), at Baker 0.5.0, on the 2 MB Duel: 20
checks, each after an edit to a one-line `local.dta`. Loading the stack afresh for each, as
the server did before, takes 106–117 ms (median of two runs; 90–243 ms in all); reloading the
kept Config takes 55–60 ms (50–79 ms), as Baker reads again only the layer whose text changed.
The previous commit's check of the same stack took 90–128 ms. The rest is the check itself
(`baker::check` and the shapes), which reads the whole merged stack. While a layer does not
read (a `local.dta` left unclosed), a check reloads, fails, and loads afresh: 94–97 ms
against 91–92 ms for a fresh load alone (medians of two runs of 20), the failed reload's cost
within the noise.

Typing at ten characters a second into the 2 MB Duel (`tools/typing_bench.py`, 13 keystrokes,
a completion asked after each), RelWithDebInfo build (Clang), against the previous commit
built the same way, two runs each:

| | Before | After |
|---|---|---|
| Completion after its keystroke, as VS Code 1.90 asks for the views (inlay hints each keystroke, the rest once typing stops) | median 186–199 ms, worst 258–332 ms | median 38–42 ms, worst 49–66 ms |
| The same, every view asked after every keystroke (a worst case) | median 326–352 ms | median 80–99 ms |
| Diagnostics settled after the last keystroke | 223–288 ms | 404 ms: the debounce, one check (216–220 ms), and at most one view |

Before, each completion ran the check its keystroke made due, and the editor sent the whole
2 MB text with each keystroke (about 20 ms to parse). A completion now costs the file's read
(Baker's lexer, 20 to 38 ms on this machine, which reads it whole: completion near the end
of the file is the worst place) and the completion itself. Of the views, the outline takes
about 54 ms (building its 5,000 symbols' JSON) and the colors 36 ms; with every view after
every keystroke, a completion waits behind one of them, which VS Code's debounce never asks
while a person types. Diagnostics settle later than before: the check now waits for the
debounce, as the plan has it, where before a completion ran it at once. An edit to the 2 MB
bottom layer itself checks in about the same time reloaded as loaded afresh (185–197 against
175–204 ms, three runs each): Baker re-parses the lowest layer that changed and those above
it, so `reload()` saves nothing there.

Baker 0.7.0 against 0.6.0, RelWithDebInfo builds (Clang), on the 2 MB Duel after an edit to
its one-line `local.dta`, the data migrated to 0.7.0's syntax for 0.7.0 (three runs of 20
checks each): a fresh load 99–103 ms against 103–116 ms, a kept reload 63–73 ms against
68–74 ms. The same within the noise.

Baker 0.6.0 against 0.5.0, the same server code, RelWithDebInfo builds (Clang), on the 2 MB
Duel after an edit to its one-line `local.dta` (three runs of 20 checks each): a fresh load
110–111 ms against 110–120 ms, a kept reload 71–86 ms against 73–77 ms. The same within the
noise.

Baker 0.1's example console sent each reply as its own write, so Nagle's algorithm held each
one for a delayed acknowledgement: the same 113 values took about 50 ms, the console's whole
budget, and the server asked Linux for immediate acknowledgements (`TCP_QUICKACK`) to bring
them to the figures above. Baker 0.2.0's console sends a frame's replies in one write
(`requirements/0013`), so the workaround is gone: against it, 113 values take 10–26 ms
(a Debug build of the server, the connection included, five runs), and 60 or 200 pipelined
requests about one frame (6–20 ms).

Baker 0.8.0 against 0.7.0, on Duel grown to 2 MB (1,773 fighters), RelWithDebInfo builds
(GCC), three runs each, by clients that do not poll: the outline after an edit (each request
reads the file again) 65 to 96 ms, against 89 to 155 ms; the code actions on a cursor move
1.2 to 3.2 ms, the first after a read 30 to 35 ms (1.2 to 2.6 and 30 to 41 ms); choosing
"Write as a row" 127 to 250 ms (159 to 240 ms); choosing a stale pin's quick fix or "Restate
as a list", two checks of the project, 295 to 347 ms (310 to 391 ms). A check after an edit to
the one-line `local.dta` takes 69 to 85 ms (one of 113 ms), the old forms' scan included.
Each of Baker's stacks at 0.8.0 (baker-dev 711db00) opens with no error or warning.

Baker 0.9.0 against 0.8.0, the same measures, three runs each by a client that does not
poll, RelWithDebInfo builds (GCC), on Duel grown to 2 MB: Format Document 82 to 106 ms (70 to
104), the first check 126 to 135 ms (126 to 142) and a check after an edit 56 to 101 ms (57
to 94), the outline after an edit 76 to 125 ms (76 to 107), a screen of 15 count hints 2.4 to
3.8 ms (2.5 to 21, one outlier), all within the noise. 0.9.0's formatting fix (alignment in
n log n, 44 s to 148 ms on 2.8 MB) is for text with long aligned runs, which the grown Duel
does not have. Each of Baker's stacks at 0.9.0 (baker-dev ecd6cb0) opens with no error,
warning or note.

Baker 0.10.0 against 0.9.0, three runs each, alternated, by a client that does not poll,
RelWithDebInfo builds (GCC), on Duel grown again to 2 MB (1,768 fighters): the first check
161 to 199 ms (173 to 207), a check after an edit to `local.dta` 69 to 114 ms, medians 82 to
91 (70 to 147, medians 86 to 101), the outline after an edit 85 to 135 ms (81 to 247, one
outlier), Format Document 95 to 238 ms, medians 103 to 114 (84 to 254, medians 99 to 120).
The same within the noise; this container is slower and noisier than the one 0.9.0 was
measured on, so the figures are not comparable with the paragraph above, only with each
other. Each of Baker's stacks at 0.10.0 (baker-dev 0a4cbde) opens with no error, warning or
note. A class added to Hearth with `(@handles on_need_critical)`, a message its C++ sends,
was a false warning until the reference's messages were declared.

## Baker

The server builds against a released Baker, `zach/baker` `v0.10.0`, through its public headers
and `baker::tools`.
`-DBAKER_EDITOR_BAKER_DIR=PATH` builds against a local checkout instead. The stacks it is
tried on come from Baker's development repository, `zach/baker-dev` (`stacks/`), which the
release leaves out.

baker-editor's own releases are tags, `v0.10.0` the first, each named for the Baker release
it builds against; `CHANGELOG.md` says what each holds.

## Requirements for Baker

When the server needs something Baker lacks, it is written down in `requirements/`, in
Baker's own terms, from `requirements/0000-template.md`. Only the text of a requirement goes
to Baker.

## License

MIT, as Baker is. The server uses [nlohmann/json](https://github.com/nlohmann/json) and its
tests use [doctest](https://github.com/doctest/doctest), both MIT.
