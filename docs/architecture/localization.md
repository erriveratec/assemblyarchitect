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

The application-wide language and tutorial settings are persisted by
`source/storage/preferences_pf`. Its plain-text `preferences.cfg` contains one
required `language = en` or `language = es` entry and an optional
`tutorials = enabled` or `tutorials = disabled` entry. Legacy language-only
files load with tutorials enabled. Canonical writes omit the tutorials entry
when enabled and write `tutorials = disabled` only when disabled, preserving
the prior default-state file bytes. The path is resolved from
SDL's writable per-user preference directory (`erriveratec/AssemblyArchitect`),
separate from packaged resources and per-player saves. A missing file is a
normal first-run condition; malformed, unsupported, or unreadable files are
reported and startup retains English. The first file is created only after a
successful player-initiated language or tutorial change. Writes use a
same-directory temporary file and atomic rename, preserving the previous
preference on failure.
`main` loads and applies a valid preference immediately after localization
catalog initialization, before level text or localized UI assets are constructed.
The escape menu hierarchy is MAIN (RESUME, FULLSCREEN/WINDOWED, SETTINGS,
EXIT), SETTINGS (LANGUAGE, TUTORIALS: ON|OFF, BACK), then LANGUAGE. Escape
returns from LANGUAGE to SETTINGS and SETTINGS to MAIN, and closes MAIN.
All three views share a centered 476x410 logical-pixel frame and stable 364x60
button hit rectangles. `escape_menu_em` derives the width from the draw
subsystem's content chrome and the shared maximum button hover bounds, reserving
at least 12 logical pixels between each expanded draw box and the content
boundary. The existing per-side 6% scaler produces a 407x67 draw box before
the 4-pixel lift; a 448-pixel frame cannot provide that clearance. Symmetric
base-button placement rounds the required frame width up to 476. Vertical
placement reserves the lifted envelope without increasing the frame height or
moving controls when hovered. `bt_calculate_visual_rect` uses the checked
`aux` percentage geometry shared with rendering; neither geometry helper reads
input or allocates. `em_menu_rect_contains_buttons` validates a candidate frame
against all views without constructing menu assets.
Language and tutorial changes persist only after a successful session change;
a write failure does not undo the current-session setting. Tutorials default to
ON and can be disabled immediately without changing per-level configuration, gameplay rules, or
tutorial step activation state. With tutorials OFF, tutorial text, arrows,
tutorial highlights, and step restrictions are removed, and operand-availability
highlights and STEP/FAST controls are available in every level; with tutorials
ON, each level's `ui.operand_highlights_enabled` and `ui.step_controls_enabled`
settings apply. The optional `ui.controls_visible_when_empty` setting shows
the execution row before an instruction is placed; it defaults to false and is
enabled in levels 00–03. When specified, it must be `true` or `false`. Empty
execution reports the existing incomplete-output result, while pending operands
continue to block execution. If startup cannot resolve the path, the menu
retries resolution on each later effective preference change (language or
tutorials); selecting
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
and checks section order, language entries, nonempty values, UTF-8, and parser
limits before publishing content. `lt_validate_files`, used by
`make validate-localization`, performs these structural checks; it does not
compare terminology, numeric claims, or meaning. `make test-level-config-hover`
separately checks matching counts of the protected tokens defined in
`tests/test_protected_text.h` for each pair of hover and challenge translations.
Lookups are borrowed until `lt_shutdown`. `main` loads and shuts down this
repository with localization.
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
The styled body layout's overflow flag is also part of candidate validity:
overflow releases the entire candidate set and preserves the prior presentation
and successful revision, while the failed revision is suppressed until a later
localization revision.
Legacy steps retain their English body and use the shared localized header and
dismissal hint. Their shared header and hint textures refresh atomically, so a
failed shared refresh retains the previous pair. If a tutorial is parsed before
localization is initialized, its multilingual steps have no localized header
or hint; rendering reports unavailable hints until localization initialization
allows the body, header, and hint to be built together.

Tutorial boxes request semantic text regions through
`tx_text_box_options_t.regions`. `text_tx` subdivides the chrome-aware content
rectangle from `dw_get_iface_content_box()` into a padded body and, for
mouse-dismissed steps, a footer below it; `draw_dw` still owns all interface
chrome. Body text wraps, centers as one block, and clips inside the body;
dismissal hints center inside the footer and are not drawn unless they fit.
The padding, gap, footer height, and footer inset are shared `text_tx`
constants, not per-level or per-language offsets. Other dialogs keep the
zero-value content region and historical bottom-message placement.

`make test-tutorial-text` validates each existing tutorial in the implemented
level range; a missing `tutorial.cfg` is allowed. Each loaded step must have a
nonempty, terminated name unique within its level; supported box, header,
dismissal, highlight, and arrow values; and nonempty English and Spanish text
in valid UTF-8. The test compares protected-token counts between languages and
checks that any `@syntax`, `@directive`, and `@warning` lines occur in the same
order. It also checks production-font glyphs, header layout, and that body text
fits its body region and any dismissal hint fits its footer. It checks structured tutorial references to instructions,
register operands, immediate visibility, and STEP/FAST controls against the
matching `level.cfg`. Separate hover and challenge layout tests check fit and
rendered text against the currently loaded translation.

Tutorial engine tests use test-owned fixtures for language selection, legacy
text, styles, transactional refresh, and state preservation. Production
tutorials and steps may be added, removed, renamed, or rewritten without
snapshot expectations, subject to the generic validation above and the
structured availability references. These checks do not establish equivalent
educational meaning or alignment of free-form prose with available interactions,
arrows, and highlights; review and interactive gameplay validation remain
necessary.

### Accepted validation scope

Corresponding tutorial `@syntax` lines are compared only by the order of
protected tokens. Numeric literals, operand values, and punctuation outside
those tokens are intentionally not compared: `@syntax` may contain localized
placeholders, and tutorial text is mutable. Recognized operands such as `rax`
and `[ib]` are still protected tokens. Exact notation remains an authoring
responsibility under the [UI language guidance](../../.github/instructions/ui-language.instructions.md)
and is verified by review. Operand feedback has a separate, stricter syntax
contract described below.

A Level 14 gameplay edge case outside localization validation has been
resolved: `WIN3` can create an empty expected output. The completion predicate
accepts it only when the output is empty and the program has read the input
through the stop value, so empty or non-reading programs do not win.

Level 16 remains classified as a future placeholder, not a completed production
level. It has level and tutorial configuration, an enum entry, a special level
handler, and reserved save slots; the progression path unlocks its ID after
Level 15. Counterevidence is that its challenge is
`PLACEHOLDER`, it has no `text.cfg`, level-text validation implements only
Levels 00–15, and normal level-selection dispatch exposes only sectors 0 and 1;
the tutorial update path also ends at Level 15. Its resources are included
under the packaged `data` tree. Its tutorial is outside the implemented-level
validation loop; legacy parsing and language behavior use a test-owned fixture.
These conflicting signals leave its mechanics and progression provisional; a
separate product decision is needed before treating it as production-ready.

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
language change. The escape menu owns one active view at a time: its main,
settings, or language-selection view, including the heading and button assets.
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
typed `message.click_anywhere` key; the Instruction Feedback modal and legacy
tutorial steps use it. Multilingual tutorial steps instead create their own
hint from the tutorial-only `message.click_to_continue` key through
`tx_create_tutorial_dismiss_hint_for_language()`, so tutorial wording can
change without altering other dialogs. The shared dismissal hint and all shared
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
