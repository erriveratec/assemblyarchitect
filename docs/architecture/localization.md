# Localization foundation

`localization_l10n` owns the current language and immutable catalogs. English
is canonical and is selected on successful initialization. Spanish is available
when its catalog parses successfully, including when it is incomplete. A missing
or malformed Spanish catalog is reported and unavailable; an invalid English
catalog prevents initialization. Before publishing state or loading Spanish,
initialization requires English to contain every registered key, reports all
missing keys in registry order, and discards the temporary catalog on failure.
English failure also clears any pre-initialization warning identities. Additional
English keys are allowed at runtime. Reinitialization is rejected until shutdown.
Shutdown releases catalog storage and warning identities, and is repeatable.
Catalog pointers returned by lookup are borrowed until shutdown; failure
placeholders have static lifetime. No UI, save, or SDL resources are owned here.
The read-only language revision starts at 1 after successful initialization,
changes only when a different available language is selected, wraps from
`UINT64_MAX` to 1, and resets to 0 at shutdown. Cached UI compares revisions for
equality. Explicit-language typed lookup lets owners stage replacement assets
without changing the active language; it reports lookup diagnostics against
the requested language.

The application-wide preferred language is persisted by
`source/storage/preferences_pf`. Its plain-text `preferences.cfg` contains one
canonical `language = en` or `language = es` entry. The path is resolved from
SDL's writable per-user preference directory (`erriveratec/AssemblyArchitect`),
separate from packaged resources and per-player saves. A missing file is a
normal first-run condition; malformed, unsupported, or unreadable files are
reported and startup retains English. The first file is created only after a
successful player-initiated language change. Writes use a same-directory
temporary file and atomic rename, preserving the previous preference on failure.
`main` loads and applies a valid preference immediately after localization
catalog initialization, before level text or localized UI assets are constructed.
The escape-language menu persists only a successful change; a write failure
does not undo the current-session language. If startup cannot resolve the path,
the menu retries resolution on each later effective language change; selecting
the current language and rendering perform no preference I/O. The menu borrows
the startup path buffer, whose empty value requests retry; a NULL path retains
the explicit persistence opt-out. Recovered paths are local to the save call.
Storage functions accept an explicit path, allowing tests and callers to isolate
preferences from the real user directory.

The immutable registry in `localization_l10n` is the source of truth for
required code-owned keys. Its typed identifiers map to stable catalog names,
not translated values; the catalogs own the translations. Code-owned strings
should use typed lookup. The checked string-key lookup remains available for
future data-owned references. Both paths use the same binary search, fallback
and diagnostics, without allocation or file access. Invalid typed identifiers
are rejected; key names have static lifetime. Lookup returns explicit direct,
fallback, missing, invalid-argument, or uninitialized status.

Catalogs are UTF-8 files at `data/locales/en.cfg` and `data/locales/es.cfg`,
packaged with the existing data tree. Each line is `key = value`. Keys contain
dot-separated segments beginning with lowercase ASCII letters, followed by
lowercase letters, digits, or underscores; the limit is 128 bytes. Values must
be nonempty and at most 8192 UTF-8 bytes. ASCII spaces and tabs around keys and
values are trimmed. Blank lines and lines whose first non-whitespace character
is `#` are ignored. LF and CRLF are accepted, including an unterminated final
line. The whole line is limited to 8352 bytes. Embedded NUL, other ASCII control
characters, invalid UTF-8, duplicate keys, and backslashes are rejected. The
first `=` is the delimiter; later `=` and `#` characters are literal values.
Strict UTF-8 sequence validation is shared with the text-rendering foundation;
catalog-specific control-character rejection remains in the parser.
Escapes and multiline values are deliberately deferred; future syntax must
remain compatible with these files. Empty translations are not allowed.

Runtime warnings are deduplicated by language, key and category, with at most
128 identities per initialization. At saturation, one additional warning is
emitted and later new warnings are suppressed. Overlong keys share an invalid
identity. The strict `make validate-localization` command uses the same parser,
checks the registry for invalid or duplicate names, validates each catalog
against it, and separately reports parity differences in key order. Missing
registered keys fail even when absent from both catalogs; unknown keys fail
even when present in both. The shipped catalogs currently contain only the
registered representative code keys.

Level-selection hover and challenge prose are authored as data rather than
code-owned UI keys. `level_text_lt` loads the English/Spanish text from
`data/levels/00/text.cfg` through `data/levels/15/text.cfg`, beside each level's
mechanics and tutorial. Each file has an ordered `[hover_message]` section with
`en = ...` and `es = ...` values, followed by a `[challenge]` section with
`en_begin`/`en_end` and `es_begin`/`es_end` blocks. Challenge blocks may contain
multiple lines. The canonical `level.cfg` files retain mechanics and no prose.
The loader validates complete coverage, rejects text for unimplemented levels,
and checks UTF-8 and parser limits, fixed buffer names, translated architecture
terminology, and level-specific numeric contracts before publishing content.
Generic `buffers` is prose and is translated as `búferes`, unlike the protected
complete buffer names. Lookups are borrowed until `lt_shutdown`. `main` loads
and shuts down this repository with localization.
Level-selection screens own prebuilt styled hover rows and refresh them
transactionally by localization revision while preserving the hovered button
and typewriter state. The code-window owner resolves challenge prose by level
ID and refreshes its styled challenge by revision; a failed replacement leaves
the previous challenge and program state intact. This is separate from the
typed `localization_l10n` key registry. Validation is included in
`make validate-localization` and `make verify`.

Tutorial configurations remain in each level's `tutorial.cfg`. A step may keep
the legacy `text_begin`/`text_end` block or provide adjacent
`text.en_begin`/`text.en_end` and `text.es_begin`/`text.es_end` blocks; a step
must use exactly one representation. Legacy content is explicitly presented
as English, while bilingual content selects from its owned English and Spanish
strings. `tutorial_tr` stages file parsing before replacing the active tutorial
and refreshes its styled text cache transactionally when the selected language
revision changes. For multilingual steps, the step owns its localized header
and, when mouse-dismissed, its localized dismissal hint alongside the body.
All applicable assets are staged and swapped together, so a failed header,
body, or hint refresh retains the last coherent presentation. The text owner
supplies header and hint creation and drawing helpers; header keys follow the
standard English fallback rule, while missing required body/hint translations
or any required texture failure aborts the step refresh.
Legacy steps retain their English body and use the shared localized header and
dismissal hint. Their shared header and hint textures refresh atomically, so a
failed shared refresh retains the previous pair. If a tutorial is parsed before
localization is initialized, its multilingual steps have no localized header
or hint; rendering reports unavailable hints until localization initialization
allows the body, header, and hint to be built together.

Levels 00–15 are fully bilingual: Levels 00–12 contain 71 multilingual steps,
Level 13 has 7, Level 14 has 6, and Level 15 has 1, for 85 multilingual steps.
The 86 textual steps across Levels 00–16 leave one legacy English step in
Level 16. Frozen pre-migration fixtures cover Levels 00–15; the Level 03
fixture matches its committed tutorial byte-for-byte before migration. The
migrations preserve behavior, ordering, and parsed English text; no generic
fallback was added. Legacy support remains necessary for the explicit Level 16
exception, and multilingual steps require both languages.

The Level 08 Spanish tutorial names `JMP` as unconditional and clarifies that
returning to an earlier label re-executes the sequence. Level 10 specifies that
`ADD rax, 5` adds to the current value and stores the result back in `rax`.
These contextual clarifications match implemented behavior; no material English
conflict or deferred English correction was found for Levels 08–12. Levels 09,
11, and 12 retain their address-only tutorial support.

Levels 13–15 teach conditional control flow using the visible `ZF` label.
Spanish distinguishes `CMP`'s flag update from `JE`/`JNE` consulting that flag;
the comparison examples and flag expressions retain their machine syntax.
Level 15 remains address-only. The existing Level 13–15 English is semantically
consistent with comparison, flag, and jump behavior, so it remains unchanged.
Their frozen fixtures, parsed behavior and English, protected tokens, win
condition semantics, Spanish selection, and production-font layout are covered
by automated tests. No mechanics or runtime behavior changed.
The win-condition audit found a separate Level 14 edge case: when no `7`
occurs before `0`, `WIN3` builds an empty expected output, but the current
completion predicate does not accept an empty output. This can make such an
input unwinnable; mechanics and input generation remain unchanged in this
localization batch and require a separately approved gameplay fix.

Level 16 remains the sole legacy step and is classified as a future placeholder,
not a completed production level. It has level and tutorial configuration, an
enum entry, a special level handler, reserved save slots, and the progression
path unlocks its ID after Level 15. Counterevidence is that its challenge is
`PLACEHOLDER`, it has no `text.cfg`, level-text validation implements only
Levels 00–15, and normal level-selection dispatch exposes only sectors 0 and 1;
the tutorial update path also ends at Level 15. Its resources are included
under the packaged `data` tree, but tests treat it only as a parseable legacy
tutorial/progression boundary, not localized implemented content. These
conflicting signals leave its mechanics and tutorial provisional; translating
it now would imply production readiness. Preserve it unchanged until a separate
product decision addresses its selection/progression status. No Level 16
fixture was added and legacy parsing remains active.

Automated fixture, semantic, switching, and production-font layout checks cover
the migration; representative interactive gameplay validation remains
outstanding.

Level 04's `introduce_execution_controls` English text refers to `STEP` and
`FAST`, but the interface renders icon-only controls rather than those labels.
The Spanish text describes the visible icons and their implemented actions;
the English wording and behavior remain unchanged, and a separate wording
correction is recommended.

Level 02's `review_reuse` step appears after its two instructions are assembled
but before execution. Its English text says that `rax` already retains the
value loaded from `[ib]`; the Spanish text describes that value as retained
when the first instruction executes. English and behavior remain unchanged in
this migration; a separate English correction is recommended.
Several overview steps frame future work as an immediate action while editing
is disabled. The Level 00 incomplete-output guidance also requires Back before
editing, and the Level 01 completion step disables the operations described as
available in English. Level 03's `complete_execution` step likewise says
“Complete the challenge” while `code_editable` is disabled until the
mouse-press dismissal. Its Spanish uses the contextual, goal-oriented wording
“Prepárate para completar el desafío”; the existing English and behavior remain
unchanged, and a separate English correction is recommended. The approved
Spanish wording describes the available immediate action or upcoming objective
without reproducing the restriction conflict.

The shared SDL text-texture path validates UTF-8 before rendering, and text
measurement uses SDL_ttf's UTF-8 APIs. Typewriter progression advances at UTF-8
code-point boundaries. Escape-menu strings are borrowed only while constructing
textures; the menu retains the resulting textures, not catalog pointers.
SDL configuration owns the production font resource name and point size.
Production loading and the shared test fixture resolve that resource with
`ax_get_resource_path`, so development tests and the app bundle use the same
PxPlus IBM VGA 8x16 Unicode font (v2.2). Its CC BY-SA 4.0 attribution and license
notice are stored beside the asset and copied with the `fonts` resource folder.
UTF-8 rendering tests verify accented-letter glyph structure as well as
code-point coverage and exact catalog bytes.

Cached localized text is refreshed explicitly by its owning UI module after a
language change. The escape menu owns one active view at a time: its main view
or language-selection view, including the heading and button assets.
`em_refresh_escape_menu_text` transactionally rebuilds only the current view
from the current language and display mode without changing menu visibility.
View transitions stage the destination assets before replacing the current
view. Language selection stages the localized language view before committing
the new localization state; failure restores the previous language and assets.
The main view is built transactionally when Back is selected, so it reflects
the current fullscreen state without prebuilding hidden assets. Interface
buttons own their label textures.

The reset dialog owns its heading, wrapped question, buttons, and visibility.
It builds those assets transactionally during initialization and refreshes
lazily when opened, checked for input, or rendered after the localization
revision changes. Refresh preserves visibility and button enabled/hover state;
a failed revision keeps the prior coherent assets and is retried when the
dialog is opened again or a later revision is observed. Reset-dialog teardown
runs before localization shutdown.

The title prompt, player-selection heading and lore, sector-selection heading
and names, and the implemented level-selection screens cache their localized
assets by revision and refresh them through their owning screen. Replacement
assets are staged before the cached assets are replaced; the screens retain
their in-progress typewriter state, and selection buttons retain their
enabled/hover/animation state. Typewriter refresh preserves the visible
UTF-8-code-point prefix, timing, and completion state. Player codenames,
`ASSEMBLY ARCHITECT` branding, and the existing visible `SECTOR [nn]`
level-screen heading remain unchanged. `SELECT LEVEL` is localized for level
screen layout but is not a displayed label. The sector-selection list is
centered as one envelope using its widest localized label; each button retains
its natural width and shares the same left edge, independently of heading
width. Its existing title-tied separator geometry remains unchanged. Only level
sectors 0 and 1 are currently implemented. Other cached screens are not
automatically refreshed.

The run-result owner maps every accepted mechanics operation ID to one typed
message key and caches the result messages, success/failure headings, and
localized Back/Continue buttons. It stages a complete asset set for the active
language, then replaces the prior set only after every styled message, heading,
and button has been created. The owner compares the localization revision from
`rr_update` and `rr_render`; a failed revision keeps the last coherent set and
is not retried on every frame. A later revision or new result presentation may
retry. Refresh preserves the presented operation, sound-played state, and
button enabled/hover state, and retains no borrowed catalog strings. Button
objects own their label textures; the run-result owner owns the headings and
styled message objects. An open result becomes current-language before it is
next drawn visibly, while a closed result uses the current language when next
presented.

Operand feedback remains data-owned player-facing prose in complete English
and Spanish CFG files (`data/operand_feedback.cfg` and
`data/operand_feedback_es.cfg`). This bounded stage uses complete files rather
than introducing a second text-only parser; `operand_feedback_of` strictly
validates their section and diagnostic order, complete four-diagnostic
coverage, fallback identity, box/header/dismissal metadata, authored warning
and directive roles, protected architecture terms, and byte-identical ordered
syntax examples before either locale can be published. This parity requirement
is the guard against duplicated behavior metadata drifting. The technical
header identity remains `instruction_feedback`; its rendered label is a
code-owned typed localization key. Generic `operand` is natural-language
pedagogy and is translated as Spanish `operando`. Natural-language
architecture terms are translated in Spanish prose (`Register` to `Registro`,
while the complete names `Input Buffer [ib]` and `Output Buffer [ob]` remain
unchanged). Executable identifiers such as `rax`, buffer operands, mnemonics,
and syntax remain exact.

The Instruction Feedback UI owns the active repository, prebuilt styled
messages, and localized heading texture. It requires initialized localization,
loads both CFGs via resource paths, validates and lays out the selected language
before committing initialization or a revision refresh, and preserves the
active diagnostic by stable ID across swaps. The owner checks revision during
active update/draw and before opening a message, so language changes are
rendered before the next visible modal frame without per-frame file I/O.
Failed refresh keeps the previous coherent state and records the failed
revision; the next revision or explicit new presentation may retry. A closed
modal builds the current language on its next presentation. Teardown runs before
localization shutdown.

The shared text owner (`text_tx`) owns global bottom-message and semantic
header textures. Shared headers map stable IDs to typed keys for system
message, system notice, system warning, instruction, and instruction feedback;
the feedback header reuses `dialog.instruction_feedback.heading`, also used by
the separately owned Instruction Feedback UI. `TX_MSG_CLICKANY` resolves the
typed `message.click_anywhere` key. The shared dismissal hint and all shared
headers are cached against one committed localization revision and staged as
one replacement set. A changed revision replaces the set only after every
required texture is created; failure retains all prior textures and does not
retry every frame. A later revision or an explicit retry can retry. This
preserves coherence for legacy tutorials, which keep their English body while
using the selected-language shared header and hint. Multilingual tutorials
instead own per-step headers and hints, so their body, header, and applicable
hint commit together without depending on a shared-resource refresh. During an
Instruction Feedback refresh, its owner stages the new body and separately
owned heading first, asks `text_tx` to commit its shared set, and only then
swaps the modal assets. A failed shared refresh therefore keeps the previous
modal, header, and hint state. The other global bottom messages remain unchanged.
The shared interface-box renderer measures each header against its actual
header area and reduces the rendered height only when required to keep the
complete label within that area; labels that already fit retain their existing
size.

The register, immediate, and instruction-roster category headings are typed
code-owned localization keys. Their panel owners retain only the rendered
textures and the localization revision used to build them; a changed revision
stages a replacement before releasing the prior texture. A failed replacement
retains the last coherent heading and is not retried every frame. Register and
immediate heading bounds are supplied by their owning panels and are used by
arrow placement; the instruction-roster heading is fitted to the existing
heading width. Refresh changes presentation only and does not rebuild registers,
immediates, instructions, or gameplay state. The complete visible names
`Input Buffer [ib]` and `Output Buffer [ob]`, executable identifiers, and
serialization markers remain language-neutral.
