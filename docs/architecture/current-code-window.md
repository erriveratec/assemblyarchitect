# Current Code Window

This inventory describes observed behavior in the current implementation, not a
claim that every invariant is proven.

## Files and State

| Existing file | Responsibility |
| --- | --- |
| `source/code_window_cw.c` | Orchestration and remaining compatibility implementation: SDL-backed line construction and clone factories, label/jump operand rebuilding, save entry points, hit acquisition, layout coordination, wheel scrolling, execution-follow reveal, and animation claims |
| `source/code_program_cp.{c,h}` | Ordered line owner using existing `List`; production and direct-source fixtures use read-only indexed and iterator APIs, with no raw-list compatibility view |
| `source/control_flow_cf.{c,h}` | Production stable identity assignment, v1 positional target translation, target repair/resolution, validation and jump execution-state intervals; SDL operand presentation remains in `cw_*` |
| `source/code_layout_cly.{c,h}` | Pure value-based rectangle, spacing, offset, row-position, reveal-scroll range, and strict-boundary hit calculations; some geometry remains in `cw_*` |
| `source/code_edit_ce.{c,h}` | Explicit edit-session state, result-valued operand/line mutations, reusable result-valued deep cloning, and pending-operand queries used by production callers |
| `source/gameplay/operand_feedback_of.{c,h}` | Strict locale-CFG repositories for stable operand-feedback diagnostics; validates exact diagnostic and behavior-metadata parity, protected terms, and syntax between locales |
| `source/ui/instruction_feedback_if.{c,h}` | Instruction Feedback controller; owns localized styled messages and heading textures, refreshes them transactionally by localization revision, captures modal pointer input, and preserves the pending edit session |
| `source/ui/tutorial_review_trv.{c,h}` | Tutorial Review controller; owns localized explanation presentation assets and page navigation, while borrowing tutorial source text only during asset construction |
| `source/code_interaction_ci.{c,h}` | Pure ordered hit-result-to-action translation, used by the stage edit dispatcher |
| `source/code_renderer_cr.{c,h}` | Line/operand/grouped-label/comma/line-number, challenge/code-box and stage-title presentation with explicit renderer texture ownership |
| `source/code_window_cw.h` | Public `cw_*` compatibility surface, SDL rectangles, borrowed line pointers; MAX_CODE_LINES 99 |
| `source/code_window_cw_internal.h` | Pure rectangle/highlight helpers and CW_CHALLENGE_TEXT_TESTING factory seam |
| `source/code_line_cl.{c,h}` | Instruction/operand/line allocation, destruction, IDs, state, button ownership |
| `source/list.{c,h}` | Generic nodes; values are managed by callers |
| `source/stages.c` | Edit/input sequencing, held-line state, stage initialization/destruction, run/reset/result orchestration, modal frame priority, and the background-validation gate: when the visible win condition is first met it freezes the visible run, starts one `vd_session_t` (held in `level_flags_t`, so every flag reset cancels it) and advances it by `STAGE_VALIDATION_STEPS_PER_FRAME`; only `VD_PASSED` sets `MC_WIN` and unlocks the next level, a counterexample sets `VALIDATION_FAILED`, and unavailability or budget exhaustion sets `VALIDATION_UNAVAILABLE`, which `run_result_rr` presents with a neutral heading and no success/failure status icon. While validating only STOP is accepted. The `VALIDATION_FAILED` result offers Inspect: it copies the session's counterexample, runs the normal level reset with `bf_replace_input_list` in place of input generation (so `wc_reset_condition` rebuilds the expected output from that input) and marks `level_flags_t.inspecting`; the unchanged program then runs on it in the animated engine. A visible success while inspecting yields `VALIDATION_UNAVAILABLE` instead of validating or unlocking; any program edit (`code_updated_actions`) or flag reset ends inspection, and the next reset generates input again |
| `source/storage/save_sv.c`, `source/file_fl.c` | Text saves, level configuration, code serialization and storage delegation |
| `source/storage/preferences_pf.c` | Global language and tutorial preference parsing and atomic persistence, independent of player progress |
| `source/game_mechanics_mc.c` | Execution, register/buffer transfers, jump dispatch |
| `source/gameplay/instruction_semantics_sm.{c,h}` | Pure ADD/CMP arithmetic, zero-flag derivation, JE/JNE decisions, immediate-operand values and the execution-completion rules (`sm_completion_checkpoint` for the per-frame early finish, `sm_program_end` for natural program end); no gameplay, graphical or audio state. `game_mechanics_mc.c` calls it at its existing commit points and completion checks, and `immediates_im.c` uses it for the immediate grid values |
| `source/gameplay/execution_context_ec.{c,h}` | Isolated, fixed-size execution state (registers, ZF, copied input, output, instruction position, status, step budget) that borrows a program read-only; no visible-gameplay caller |
| `source/gameplay/headless_execution_hx.{c,h}` | One-step headless driver (`hx_step`) that executes MOV/ADD/CMP/LABEL/JMP/JE/JNE on an `ec_context_t` through `instruction_semantics_sm` and read-only `cf_resolve_jump`; reports structured results. With a NULL goal it only executes; with an `hx_goal_t` built by `hx_goal_init` from a `wc_config_t` (expected values and required input reads come from `win_condition_wc`) it checks the output prefix after each output write and evaluates `sm_completion_checkpoint` after each input read and output write (the only events that change the visible per-frame predicate), and applies `sm_program_end` at natural program end. Success is `HX_COMPLETED` / `EC_STATUS_COMPLETED`; level progression is not evaluated. It has no gameplay caller; because `win_condition_wc.c` still contains the buffer-backed gameplay API, its test links against SDL |
| `source/gameplay/input_generation_ig.{c,h}` | Owns the input-property types (`input_properties_t`, input types and modifiers, re-exported by `buffers_bf.h`) and the single interpretation of them as values (`ig_generate_values`) from a caller-supplied random source; no buffer, texture or global state. `bf_generate_input_list` calls it with `rand()`, producing the same values and `rand()` sequence as before; `ig_forced_slot_count` and the forced-slot argument let validation choose the stop-value position within the same range gameplay draws from |
| `source/gameplay/validation_vd.{c,h}` | Reproducible multi-run validation: generates up to `VD_MAX_CASES` distinct inputs with `input_generation_ig` and a local seeded xorshift generator (never `rand()`), cycling forced stop positions, and judges each case only by `hx_goal_init`/`hx_step`. Caller-owned `vd_session_t` advanced by a step quota (`vd_begin`/`vd_advance`); stops at the first failure and keeps its input and `hx_result_t` reason as the counterexample. The per-case step budget scales with program length and input count; budget exhaustion is a counterexample. `stages.c` gates level completion on it and reports budget exhaustion as inconclusive rather than as a failed algorithm |
| `source/gameplay/win_condition_wc.{c,h}` | Parses win conditions and owns the single set of expected-output formulas, required-input-read rule and output comparisons as data-driven functions over caller-supplied `int` arrays (`wc_parse_config`, `wc_build_expected_values`, `wc_required_input_reads`, `wc_values_match_prefix`, `wc_values_satisfied`). The gameplay API copies the input, output and expected lists into temporary arrays, delegates to those functions and materializes the expected list with each value's source-input type; it still owns the active condition and expected-output list globals. `wc_get_condition` exposes a copy of the active condition. Execution completion is sequenced by `game_mechanics_mc.c` through the shared `instruction_semantics_sm` rules, and `stages.c` still authorizes `MC_WIN`, after background validation passes |
| `source/semantic_ids.h` | SDL-free `NO_VALUE`, instruction and operand identifiers, re-exported by `aux.h` and `code_line_cl.h` |
| `source/gameplay/code_state_cs.c` | Held-line and code-state queries for tutorial/interaction decisions |
| `source/level_text_lt.{c,h}` | Strict English/Spanish repository loaded from each implemented level's `text.cfg`; canonical mechanics remain in `level.cfg` |
| `source/tutorial_tr.{c,h}` | Tutorial metadata, staged loading, and transactional localized presentation; multilingual steps own their body, header, and applicable dismissal hint, while legacy bodies remain English |

The current working tree consolidates the program, edit session, renderer assets,
challenge/stage assets, label allocator, code/scroll/text rectangles,
CODE_BOX_W/CODE_BOX_Y, highlight flags/phases, pending scroll and three active
jump button-animation claims in one private `code_window_state_t`. It remains one
compatibility singleton, not independent contexts. A challenge text factory
callback exists only under the test define. `stages.c` still retains held-line
state across frames. SDL renderer/font/window globals live in `source/sdl_config.c`.

## APIs and Main Callers

The header exposes program lifecycle; saved-line construction and post-load jump
presentation repair; click/right-click/operand detection; pending-state
cancellation; held-instruction editing; layout/scroll setters and queries;
drawing/highlights and sorting. Semantic execution reset, operand-slot state
transitions, and pure instruction spacing are delegated to `control_flow_cf`,
`code_edit_ce`, and `code_layout_cly`; the reset coordinator remains in `cw_*`
to release presentation animation claims. `cw_get_visible_code_rect` provides
the border-inset viewport in logical-canvas coordinates, and
`cw_scroll_to_reveal` clamps the controller-owned pending scroll so an execution
row remains visible while the existing eased frame advancement moves content.
The renderer clips scrolling content and pending operand outlines to this same
interior, intersecting and restoring any existing SDL clip. The challenge text,
its plain outline, and the stage title scroll with the code lines, so they share
that clipping scope. The pulsing challenge frame (clamped to the Code Window
frame), the code-box highlight, and the held-instruction preview are drawn
outside it.
Scroll advancement no longer depends on pointer hover; wheel input itself is
still acquired only while the pointer is over the code window.
`cw_get_append_insertion_slot_rect` returns the full instruction-button bounds
for `cp_count(program)` in the current committed logical-canvas layout. It
fails without changing its output when the program, scroll/layout, or renderer
assets are unavailable, or when the program has reached `MAX_CODE_LINES`.
The public API includes `code_line_t *` and `operand_t *`, not opaque model IDs.
Program membership, ordering, count and indexed reads use `code_program_cp`;
execution jump transitions use `control_flow_cf` directly.

`ce_replace_operand_with_diagnostic` remains a domain operation: CE asks
`cl_is_op_compatible` for the final validity decision, then classifies a rejected
candidate by instruction, slot, attempted operand, and selected counterpart.
Stages pass selected operands through that API and open feedback only for
`CE_INCOMPATIBLE_OPERAND`. The feedback repositories resolve stable diagnostic IDs from
`data/operand_feedback.cfg` and `data/operand_feedback_es.cfg`; parity validation
keeps their duplicated behavior metadata aligned. They do not duplicate
compatibility rules.

Stages call editing, sorting, drawing, and cleanup. Level initialization creates
the program, configures assets, and loads saved code. Storage calls
`cw_add_saved_line` and `cw_update_saved_jump_instructions`; file serialization
reads ordered lines from `code_program_cp`. Game mechanics applies jump transitions
through `control_flow_cf`. Tutorials, operand highlights, arrows, and code state
use owning model/edit modules for migrated reads, while geometry and hit acquisition
still use controller adapters.

`level_text_lt` parses every implemented level's adjacent `text.cfg` before
application initialization and returns borrowed prose by stable level ID.
`level_config` owns canonical level mechanics; level-selection screens own
localized styled hover caches, and `code_window_cw` owns the currently rendered
challenge text and refreshes it by localization revision. A failed text refresh
preserves the prior visible presentation and does not mutate mechanics, program,
or save state. `tutorial_tr` owns parsed tutorial step text, including
language-specific strings for migrated steps and the styled presentation cache.
Legacy tutorial blocks remain supported and are presented as English; parsing
is staged. A multilingual step owns its localized body and header, plus its
dismissal hint when mouse-dismissed, and replaces every applicable asset only
after all required assets are built successfully. Legacy steps keep the shared
localized header and dismissal hint.

Right-click cloning routes through `cw_clone_rclicked_line` to
`ce_clone_line`. The edit-layer API owns rollback and editable-state derivation;
the controller factories construct fresh SDL-backed instruction and operand
objects. The stage only enters held-line placement after `CE_OK`. LABEL lines
remain ineligible for right-click cloning, matching `cw_chk_rclick_code`.

## Ownership and Lifetime

`code_program_cp` owns inserted line values and destroys them through the registered
line destructor. `cw_destroy_code_window_assets` destroys program lines before
destroying the model; renderer textures have separate process lifetime and are
released by `cw_destroy_renderer_assets` at app shutdown. `cw_clear_code_list` destroys
values/nodes but retains the list container. `List_destroy` does not destroy values.
A line owns its instruction and operands, which own buttons/textures through their
destructors. `operand_t.jptr` borrows a target line; it must not free that line.
Getters return borrowed lines invalidated by removal/clear/destruction. New cloned
lines, labels, and jump operands are allocated values transferred to their caller
or list/line owner; ownership is mostly implicit in the current API.

`ce_replace_operand` transfers the new operand to the line on `CE_OK` and returns
the previous operand to the caller, which must destroy it only if non-NULL. Empty
slots return NULL. On failure, the caller retains the new operand. The
`cw_assign_op_to_line` adapter consumes its argument, destroying it on failure;
on success it destroys only a non-NULL displaced operand. `cl_destroy_operand`
continues to require a non-NULL argument. Edit and controller-selection tests
cover empty slots, state transitions and exactly-once replacement cleanup.

The stage diagnostic adapter also consumes every attempted operand: successful
selection transfers it to the line; rejection destroys only the candidate and
leaves the selected operand and active CE session unchanged. Each feedback repository owns its parsed strings. The UI controller builds and
validates both locale repositories, stages only the active language's styled
messages and localized header, then swaps a complete set when the localization
revision changes. On a failed refresh, the prior messages and active diagnostic
remain intact; a failed revision is not retried per frame, while a later
revision or new presentation can retry. The UI controller owns cached styled
rows and SDL textures until shutdown; dismissal only clears the active
diagnostic. It does not own or mutate code lines, operands, or the CE session.

During a normal level frame, result and reset/escape UI retain priority. An active
Instruction Feedback modal captures pointer events before gameplay dispatch,
renders after level/tutorial guidance, and remains below run-result and system
menus. The closing left-press is consumed with held-release suppression; right
presses are consumed but do not dismiss, matching tutorial mouse-press behavior.
The large centered box and styled directives reuse the tutorial text APIs and
logical-canvas geometry. The shared `text_tx` owner localizes `TX_MSG_CLICKANY` and semantic header IDs
through typed catalog keys, refreshing the hint and shared headers as one set
by localization revision. The feedback owner stages its new assets before
requesting that refresh, so a failed shared-text refresh leaves the active
modal on its previous coherent language set.

The stage owns the `trv_controller_t` lifecycle. `tutorial_review_trv` caches
localized styled bodies, optional headers, navigation labels, and page counters;
it never retains tutorial-step pointers. Review entries follow tutorial file
order, omit recognized directive lines, and paginate wrapped body rows. While
open, review captures all pointer transitions and wheel input without suppressing
held releases needed by its release-activated buttons; opening and closing
suppress held releases to prevent gameplay leakage. Its centered frame uses the
large tutorial box's body dimensions plus a measured counter/button footer,
widening only if the footer requires it, independently of physical window size.
While the modal owns a frame, stages skip level editing, sorting, execution, tutorial
updates, completion checks, and unlock updates. Opening is gated while reset or
escape menus, run results, instruction feedback, or a held instruction are
active. Tutorial suspension hides guidance without deactivating the current
step; close resumes it after the modal's owned frame ends. The focused
`tutorial_text_test` covers controller pagination, navigation bounds, pointer
capture, language refresh, lifecycle, and tutorial update suspension.
`tutorial_review_stage_test` drives `stage_level()` with execution doubles and
covers stage eligibility, frame ownership through Close and Escape, execution
resumption without a duplicate step, deferred completion and unlock/save
calls, background-control drawing inertness through
`sb_set_modal_input_blocked`, and review-button geometry across resize. Real
assets, sound, and execution outcomes still require the release gameplay smoke
test.

`ce_clone_line` returns an independent line owned by the caller. On failure it
returns an explicit status, leaves the output NULL, and destroys all successfully
constructed clone objects. Its presentation factories construct fresh instruction
and operand objects with independent buttons and textures. Ordinary instructions
deep-copy every present operand, preserve missing slots, and derive completeness
from those slots. JMP/JE/JNE clones contain a fresh instruction only and start as
`MISSING_OP1`; they never copy `op1`, `jptr`, or target identity, even when the
source jump is complete. After the copy is placed, the existing automatic-label
workflow creates and assigns one independent target LABEL. The source jump and
LABEL remain unchanged. LABEL lines remain ineligible for right-click cloning.
Clone coverage is in `code_line_clone_test` and `automatic_jump_label_test`,
including construction and automatic-label transaction rollback, held placement,
highlight independence, reordering, and v1 code serialization/reconstruction.

Jump replacement validates the target LABEL and its nonzero stable identity,
not the positional operand `id`; ordinary REG/BUF/IMM validation is unchanged.
The session has no program reference, so the controller checks target membership
and establishes label identity before calling the edit module. A missing operand
target identity is filled from the label on successful replacement; a conflicting
identity is rejected without replacing the operand.

`cw_create_automatic_jump_label` is the stage/controller adapter for new jumps. It
inserts one candidate label and preserves held-line positioning, then uses a
private result-returning assignment helper.
The helper transfers the operand only on success; failure retains caller ownership.
The transaction removes and destroys its candidate label and destroys any unassigned
candidate operand on failure. On success the jump is COMPLETE and its edit session
is idle. The existing void assignment wrapper retains consume-on-failure behavior.
`automatic_jump_label_test` covers the real stage/controller path, repeated updates,
insertion/operand-allocation/invalid-target rollback, replacement cleanup and target
highlighting, off-program rejection, and forward/backward v1 loading.

Held-line pointers and animation claims can outlive an individual frame. Code
releases animation claims before relevant operand/list changes. Proving all partial
initialization and concurrent animation-writer paths safe remains outside current
coverage; do not infer safety from normal destructor tests alone.

## Labels, Jumps, and Persistence

`operand_t` contains a button, integer ID, borrowed `code_line_t *jptr`, and the
working tree's program-local `target_label_identity`. Labels hold a nonzero
`label_identity`; IDs are assigned after saved lines are loaded and retained when
labels move. Display labels are regenerated; jump operand `id` continues to encode
the current list position for v1 persistence, while execution resolves identity
through `control_flow_cf`.
After edits, `control_flow_cf` repairs logical target links while
`update_label_instructions` and `update_jump_instructions` still rebuild SDL
label/jump operands or mark missing targets MISSING_OP1.
Deleting a jump through the held-instruction path also removes its target label.
Shared-target behavior and all deletion-order combinations lack dedicated coverage.

Storage format v1 uses `[player]`, `[level NN]`, `unlocked`, `code_begin`/`code_end`.
`cw_add_saved_line` mutates its input token buffer, constructs SDL-backed buttons,
and appends a line. Jumps initially store numeric positions, then storage performs
one post-load repair after every line has been read. `cf_apply_jump_execution`
uses resolved target identity and program order to mark the existing forward and
backward execution intervals COMPLETE or EXECUTED.
`file_fl.c` serializes instruction/operand IDs; incomplete ordinary operands use `_`.
Save updates write a `.tmp` file and rename it. No save round-trip guarantee is
established by the present test inventory.

## Coupling and Existing Evidence

Semantic lines contain UI buttons. Construction needs text textures, renderer,
fonts, dimensions, and operand factories from registers/buffers/immediates.
The held-instruction function both edits the list and moves/draws buttons using
mouse state. Drawing shares animation, escape-menu, and typography state. Tutorials
consume pending/execution/highlight state; stages coordinate frame order and results.

All original tests remain registered. Standalone tests cover layout, program,
control flow, edit, interaction and renderer non-mutation. `code_window_cw` still
owns edit orchestration and substantial layout, interaction and control-flow
presentation adaptation. Most relevant tests are operand_change_selection, operand_highlights,
tutorial_text (challenge lifecycle),
highlight_animation_sync, modal_pointer_capture, run_result_render_order,
execution_arrow_geometry, tutorial_arrow_animation, text_box_layout, and
display_resize. Other tests cover buffers/registers/value transport/config/outline.
Several include production C directly with macro substitutions and Make link
exclusions. Tests use controlled animation phases/software rendering, not real
window/audio acceptance. Remaining evidence gaps include allocation-failure
rollback, full edit rollback across allocation and list failures, active-renderer
pixel equivalence, complete renderer non-mutation snapshots, and real gameplay
save/load smoke testing on this continued tree.
