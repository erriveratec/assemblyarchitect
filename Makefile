############################
# Project configuration
############################

APP_NAME = AssemblyArchitect
EXEC     = assemblyArchitect

S_DIR = source
B_DIR = .

DATA_DIRS = sound fonts data img
APP_ICON = icon.icns

S_FILES := $(shell find $(S_DIR) -type f -name '*.c')
S_HEADERS := $(shell find $(S_DIR) -type f -name '*.h')
# Tests: tests/<feature>_test.c, executable build/tests/<feature>_test, target test-<feature-with-hyphens>.
TEST_BUILD_DIR := build/tests
TUTORIAL_TEXT_TEST_EXEC = $(TEST_BUILD_DIR)/tutorial_text_test
TUTORIAL_TEXT_TEST_SOURCE = tests/tutorial_text_test.c
TUTORIAL_EXECUTION_TEST_EXEC = $(TEST_BUILD_DIR)/tutorial_execution_test
TUTORIAL_EXECUTION_TEST_SOURCE = tests/tutorial_execution_test.c
TEST_SOURCES := $(filter-out $(S_DIR)/main.c,$(S_FILES))
OPERAND_HIGHLIGHTS_TEST_EXEC = $(TEST_BUILD_DIR)/operand_highlights_test
OPERAND_HIGHLIGHTS_TEST_SOURCE = tests/operand_highlights_test.c
LEVEL_CONFIG_HOVER_TEST_EXEC = $(TEST_BUILD_DIR)/level_config_hover_test
LEVEL_CONFIG_HOVER_TEST_SOURCE = tests/level_config_hover_test.c
LEVEL_HOVER_LAYOUT_TEST_EXEC = $(TEST_BUILD_DIR)/level_hover_layout_test
LEVEL_HOVER_LAYOUT_TEST_SOURCE = tests/level_hover_layout_test.c
OPERAND_CHANGE_SELECTION_TEST_EXEC = $(TEST_BUILD_DIR)/operand_change_selection_test
OPERAND_CHANGE_SELECTION_TEST_SOURCE = tests/operand_change_selection_test.c
SECTOR_COMPLETION_NAVIGATION_TEST_EXEC = $(TEST_BUILD_DIR)/sector_completion_navigation_test
SECTOR_COMPLETION_NAVIGATION_TEST_SOURCE = tests/sector_completion_navigation_test.c
TUTORIAL_REVIEW_STAGE_TEST_EXEC = $(TEST_BUILD_DIR)/tutorial_review_stage_test
TUTORIAL_REVIEW_STAGE_TEST_SOURCE = tests/tutorial_review_stage_test.c
BUFFER_LABEL_LAYOUT_TEST_EXEC = $(TEST_BUILD_DIR)/buffer_label_layout_test
BUFFER_LABEL_LAYOUT_TEST_SOURCE = tests/buffer_label_layout_test.c
EXECUTION_ARROW_GEOMETRY_TEST_EXEC = $(TEST_BUILD_DIR)/execution_arrow_geometry_test
EXECUTION_ARROW_GEOMETRY_TEST_SOURCE = tests/execution_arrow_geometry_test.c
IO_RAIL_GEOMETRY_TEST_EXEC = $(TEST_BUILD_DIR)/io_rail_geometry_test
IO_RAIL_GEOMETRY_TEST_SOURCE = tests/io_rail_geometry_test.c
CONDITIONAL_JUMP_COMMIT_TEST_EXEC = $(TEST_BUILD_DIR)/conditional_jump_commit_test
TEXT_BOX_LAYOUT_TEST_EXEC = $(TEST_BUILD_DIR)/text_box_layout_test
TEXT_BOX_LAYOUT_TEST_SOURCE = tests/text_box_layout_test.c
TUTORIAL_ARROW_ANIMATION_TEST_EXEC = $(TEST_BUILD_DIR)/tutorial_arrow_animation_test
TUTORIAL_ARROW_ANIMATION_TEST_SOURCE = tests/tutorial_arrow_animation_test.c
HIGHLIGHT_ANIMATION_SYNC_TEST_EXEC = $(TEST_BUILD_DIR)/highlight_animation_sync_test
HIGHLIGHT_ANIMATION_SYNC_TEST_SOURCE = tests/highlight_animation_sync_test.c
MODAL_POINTER_CAPTURE_TEST_EXEC = $(TEST_BUILD_DIR)/modal_pointer_capture_test
MODAL_POINTER_CAPTURE_TEST_SOURCE = tests/modal_pointer_capture_test.c
RUN_RESULT_RENDER_ORDER_TEST_EXEC = $(TEST_BUILD_DIR)/run_result_render_order_test
RUN_RESULT_RENDER_ORDER_TEST_SOURCE = tests/run_result_render_order_test.c
VALUE_BOX_TRANSPORT_TEST_EXEC = $(TEST_BUILD_DIR)/value_box_transport_test
VALUE_BOX_TRANSPORT_TEST_SOURCE = tests/value_box_transport_test.c
VALUE_BOX_LAYOUT_TEST_EXEC = $(TEST_BUILD_DIR)/value_box_layout_test
VALUE_BOX_LAYOUT_TEST_SOURCE = tests/value_box_layout_test.c
REGISTERS_HIGHLIGHT_GEOMETRY_TEST_EXEC = $(TEST_BUILD_DIR)/registers_highlight_geometry_test
REGISTERS_HIGHLIGHT_GEOMETRY_TEST_SOURCE = tests/registers_highlight_geometry_test.c
REGISTER_SELECTION_HIT_TEST_EXEC = $(TEST_BUILD_DIR)/register_selection_hit_test
REGISTER_SELECTION_HIT_TEST_SOURCE = tests/register_selection_hit_test.c
DISPLAY_RESIZE_TEST_EXEC = $(TEST_BUILD_DIR)/display_resize_test
DISPLAY_RESIZE_TEST_SOURCE = tests/display_resize_test.c
DRAWING_OUTLINE_TEST_EXEC = $(TEST_BUILD_DIR)/drawing_outline_test
DRAWING_OUTLINE_TEST_SOURCE = tests/drawing_outline_test.c
CODE_LAYOUT_CLY_TEST_EXEC = $(TEST_BUILD_DIR)/code_layout_cly_test
CODE_LAYOUT_CLY_TEST_SOURCE = tests/code_layout_cly_test.c
CODE_PROGRAM_CP_TEST_EXEC = $(TEST_BUILD_DIR)/code_program_cp_test
CODE_PROGRAM_CP_TEST_SOURCE = tests/code_program_cp_test.c
CONTROL_FLOW_CF_TEST_EXEC = $(TEST_BUILD_DIR)/control_flow_cf_test
CONTROL_FLOW_CF_TEST_SOURCE = tests/control_flow_cf_test.c
EXECUTION_CONTEXT_EC_TEST_EXEC = $(TEST_BUILD_DIR)/execution_context_ec_test
EXECUTION_CONTEXT_EC_TEST_SOURCE = tests/execution_context_ec_test.c
HEADLESS_EXECUTION_HX_TEST_EXEC = $(TEST_BUILD_DIR)/headless_execution_hx_test
HEADLESS_EXECUTION_HX_TEST_SOURCE = tests/headless_execution_hx_test.c
CODE_EDIT_CE_TEST_EXEC = $(TEST_BUILD_DIR)/code_edit_ce_test
CODE_EDIT_CE_TEST_SOURCE = tests/code_edit_ce_test.c
AUTOMATIC_JUMP_LABEL_TEST_EXEC = $(TEST_BUILD_DIR)/automatic_jump_label_test
AUTOMATIC_JUMP_LABEL_TEST_SOURCE = tests/automatic_jump_label_test.c
CODE_INTERACTION_CI_TEST_EXEC = $(TEST_BUILD_DIR)/code_interaction_ci_test
CODE_INTERACTION_CI_TEST_SOURCE = tests/code_interaction_ci_test.c
CODE_RENDERER_CR_TEST_EXEC = $(TEST_BUILD_DIR)/code_renderer_cr_test
CODE_RENDERER_CR_TEST_SOURCE = tests/code_renderer_cr_test.c
CODE_LINE_CLONE_TEST_EXEC = $(TEST_BUILD_DIR)/code_line_clone_test
CODE_LINE_CLONE_TEST_SOURCE = tests/code_line_clone_test.c
OPERAND_FEEDBACK_TEST_EXEC = $(TEST_BUILD_DIR)/operand_feedback_test
OPERAND_FEEDBACK_TEST_SOURCE = tests/operand_feedback_test.c
INSTRUCTION_FEEDBACK_MODAL_TEST_EXEC = $(TEST_BUILD_DIR)/instruction_feedback_modal_test
INSTRUCTION_FEEDBACK_MODAL_TEST_SOURCE = tests/instruction_feedback_modal_test.c
LOCALIZATION_TEST_EXEC = $(TEST_BUILD_DIR)/localization_test
LOCALIZATION_TEST_SOURCE = tests/localization_test.c
ESCAPE_MENU_LOCALIZATION_TEST_EXEC = $(TEST_BUILD_DIR)/escape_menu_localization_test
ESCAPE_MENU_LOCALIZATION_TEST_SOURCE = tests/escape_menu_localization_test.c
UTF8_VALIDATION_TEST_EXEC = $(TEST_BUILD_DIR)/utf8_validation_test
UTF8_VALIDATION_TEST_SOURCE = tests/utf8_validation_test.c
UTF8_TEXT_TEST_EXEC = $(TEST_BUILD_DIR)/utf8_text_test
UTF8_TEXT_TEST_SOURCE = tests/utf8_text_test.c
SECTOR_SELECTION_LAYOUT_TEST_EXEC = $(TEST_BUILD_DIR)/sector_selection_layout_test
SECTOR_SELECTION_LAYOUT_TEST_SOURCE = tests/sector_selection_layout_test.c
RESET_MENU_LOCALIZATION_TEST_EXEC = $(TEST_BUILD_DIR)/reset_menu_localization_test
RESET_MENU_LOCALIZATION_TEST_SOURCE = tests/reset_menu_localization_test.c
ARCHITECTURE_HEADING_LOCALIZATION_TEST_EXEC = $(TEST_BUILD_DIR)/architecture_heading_localization_test
ARCHITECTURE_HEADING_LOCALIZATION_TEST_SOURCE = tests/architecture_heading_localization_test.c
PREFERENCES_PF_TEST_EXEC = $(TEST_BUILD_DIR)/preferences_pf_test
PREFERENCES_PF_TEST_SOURCE = tests/preferences_pf_test.c
LANGUAGE_PREFERENCE_INTEGRATION_TEST_EXEC = $(TEST_BUILD_DIR)/language_preference_integration_test
LANGUAGE_PREFERENCE_INTEGRATION_TEST_SOURCE = tests/language_preference_integration_test.c
WIN_CONDITION_TEST_EXEC = $(TEST_BUILD_DIR)/win_condition_test
WIN_CONDITION_TEST_SOURCE = tests/win_condition_test.c
TEST_EXECS := \
	$(UTF8_VALIDATION_TEST_EXEC) \
	$(UTF8_TEXT_TEST_EXEC) \
	$(ARCHITECTURE_HEADING_LOCALIZATION_TEST_EXEC) \
	$(LOCALIZATION_TEST_EXEC) \
	$(ESCAPE_MENU_LOCALIZATION_TEST_EXEC) \
	$(SECTOR_SELECTION_LAYOUT_TEST_EXEC) \
	$(TUTORIAL_TEXT_TEST_EXEC) \
	$(TUTORIAL_EXECUTION_TEST_EXEC) \
	$(OPERAND_HIGHLIGHTS_TEST_EXEC) \
	$(LEVEL_CONFIG_HOVER_TEST_EXEC) \
	$(LEVEL_HOVER_LAYOUT_TEST_EXEC) \
	$(OPERAND_CHANGE_SELECTION_TEST_EXEC) \
	$(SECTOR_COMPLETION_NAVIGATION_TEST_EXEC) \
	$(TUTORIAL_REVIEW_STAGE_TEST_EXEC) \
	$(BUFFER_LABEL_LAYOUT_TEST_EXEC) \
	$(EXECUTION_ARROW_GEOMETRY_TEST_EXEC) \
	$(IO_RAIL_GEOMETRY_TEST_EXEC) \
	$(CONDITIONAL_JUMP_COMMIT_TEST_EXEC) \
	$(TEXT_BOX_LAYOUT_TEST_EXEC) \
	$(TUTORIAL_ARROW_ANIMATION_TEST_EXEC) \
	$(HIGHLIGHT_ANIMATION_SYNC_TEST_EXEC) \
	$(MODAL_POINTER_CAPTURE_TEST_EXEC) \
	$(RUN_RESULT_RENDER_ORDER_TEST_EXEC) \
	$(VALUE_BOX_TRANSPORT_TEST_EXEC) \
	$(VALUE_BOX_LAYOUT_TEST_EXEC) \
	$(REGISTERS_HIGHLIGHT_GEOMETRY_TEST_EXEC) \
	$(REGISTER_SELECTION_HIT_TEST_EXEC) \
	$(DISPLAY_RESIZE_TEST_EXEC) \
	$(DRAWING_OUTLINE_TEST_EXEC) \
	$(CODE_LAYOUT_CLY_TEST_EXEC) \
	$(CODE_PROGRAM_CP_TEST_EXEC) \
	$(CONTROL_FLOW_CF_TEST_EXEC) \
	$(EXECUTION_CONTEXT_EC_TEST_EXEC) \
	$(HEADLESS_EXECUTION_HX_TEST_EXEC) \
	$(CODE_EDIT_CE_TEST_EXEC) \
	$(AUTOMATIC_JUMP_LABEL_TEST_EXEC) \
	$(CODE_INTERACTION_CI_TEST_EXEC) \
	$(CODE_RENDERER_CR_TEST_EXEC) \
	$(CODE_LINE_CLONE_TEST_EXEC) \
	$(OPERAND_FEEDBACK_TEST_EXEC) \
	$(INSTRUCTION_FEEDBACK_MODAL_TEST_EXEC)
TEST_EXECS += $(RESET_MENU_LOCALIZATION_TEST_EXEC)
TEST_EXECS += $(PREFERENCES_PF_TEST_EXEC)
TEST_EXECS += $(LANGUAGE_PREFERENCE_INTEGRATION_TEST_EXEC)
TEST_EXECS += $(WIN_CONDITION_TEST_EXEC)
TEST_TARGETS := $(addprefix test-,$(subst _,-,$(patsubst %_test,%,$(notdir $(TEST_EXECS)))))
TEST_TARGETS := $(filter-out test-localization,$(TEST_TARGETS)) test-localization-parser
LEGACY_ROOT_TEST_EXECS := \
	$(notdir $(TEST_EXECS)) \
	highligh_animation_sync_test


############################
# Compiler
############################

CC = clang
CFLAGS = -g -I$(S_DIR)
override CFLAGS += -Wall -Wextra -Wpedantic -Werror

############################
# SDL Frameworks
############################

FRAMEWORK_DIR ?= /Library/Frameworks

SDL_FRAMEWORKS = \
    SDL2.framework \
    SDL2_image.framework \
    SDL2_ttf.framework \
    SDL2_mixer.framework

SDL_INCLUDES = \
	-isystem $(FRAMEWORK_DIR)/SDL2.framework/Headers \
	-isystem $(FRAMEWORK_DIR)/SDL2_image.framework/Headers \
	-isystem $(FRAMEWORK_DIR)/SDL2_ttf.framework/Headers \
	-isystem $(FRAMEWORK_DIR)/SDL2_mixer.framework/Headers

SDL_LINK = \
    -F$(FRAMEWORK_DIR) \
    -framework SDL2 \
    -framework SDL2_image \
    -framework SDL2_ttf \
    -framework SDL2_mixer

ifneq ($(FRAMEWORK_DIR),/Library/Frameworks)
SDL_LINK += -Wl,-rpath,$(FRAMEWORK_DIR)
endif

############################
# App bundle paths
############################

APP_BUNDLE = $(APP_NAME).app
APP_CONTENTS = $(APP_BUNDLE)/Contents
APP_MACOS = $(APP_CONTENTS)/MacOS
APP_FRAMEWORKS = $(APP_CONTENTS)/Frameworks
APP_RESOURCES = $(APP_CONTENTS)/Resources

############################
# Default target
############################

all: build

build: $(EXEC)

$(EXEC): $(S_FILES) $(S_HEADERS) Makefile
	$(CC) $(CFLAGS) $(S_FILES) -o $@ \
    $(SDL_INCLUDES) $(SDL_LINK) \
	-Wl,-rpath,/Library/Frameworks

run: build
	./$(EXEC)

.PHONY: test-assets
test-assets:
	ruby scripts/test_asset_links.rb "$(TEST_BUILD_DIR)"

$(TEST_BUILD_DIR):
	@mkdir -p $@

# Test objects are isolated from production and sanitizer builds. The common
# production objects use normal flags; test-only macro variants are separate.
TEST_SOURCE_FILES := $(wildcard tests/*.c)
TEST_OBJECT_DIR := $(TEST_BUILD_DIR)/obj
TEST_COMPILE_INCLUDES = $(SDL_INCLUDES) -F$(FRAMEWORK_DIR)
TEST_COMMON_OBJECTS := $(patsubst $(S_DIR)/%.c,$(TEST_OBJECT_DIR)/source/%.o,$(TEST_SOURCES))
TEST_SOURCE_OBJECTS := $(patsubst tests/%.c,$(TEST_OBJECT_DIR)/tests/%.o,$(TEST_SOURCE_FILES))
TEST_NAMES := $(patsubst %_test,%,$(notdir $(TEST_EXECS)))
LOCALIZATION_VALIDATE_EXEC := $(TEST_BUILD_DIR)/localization_validate

test_source_objects = $(patsubst $(S_DIR)/%.c,$(TEST_OBJECT_DIR)/source/%.o,$(1))

TEST_VARIANT_SOURCE_tr_tutorial = $(S_DIR)/tutorial_tr.c
TEST_VARIANT_OBJECT_tr_tutorial = $(TEST_OBJECT_DIR)/variants/tr_tutorial/tutorial_tr.o
TEST_VARIANT_DEFINES_tr_tutorial = -DTR_TUTORIAL_TESTING
TEST_VARIANT_SOURCE_trv_review = $(S_DIR)/ui/tutorial_review_trv.c
TEST_VARIANT_OBJECT_trv_review = $(TEST_OBJECT_DIR)/variants/trv_review/tutorial_review_trv.o
TEST_VARIANT_DEFINES_trv_review = -DTRV_TESTING
TEST_VARIANT_SOURCE_tx_styled = $(S_DIR)/text_tx.c
TEST_VARIANT_OBJECT_tx_styled = $(TEST_OBJECT_DIR)/variants/tx_styled/text_tx.o
TEST_VARIANT_DEFINES_tx_styled = -DTX_STYLED_TEXT_TESTING
TEST_VARIANT_SOURCE_tx_tutorial = $(S_DIR)/text_tx.c
TEST_VARIANT_OBJECT_tx_tutorial = $(TEST_OBJECT_DIR)/variants/tx_tutorial/text_tx.o
TEST_VARIANT_DEFINES_tx_tutorial = -DTX_STYLED_TEXT_TESTING -DTX_GLOBAL_MSG_TESTING
TEST_VARIANT_SOURCE_cw_program = $(S_DIR)/code_window_cw.c
TEST_VARIANT_OBJECT_cw_program = $(TEST_OBJECT_DIR)/variants/cw_program/code_window_cw.o
TEST_VARIANT_DEFINES_cw_program = -DCW_PROGRAM_TESTING
TEST_VARIANT_SOURCE_cw_tutorial = $(S_DIR)/code_window_cw.c
TEST_VARIANT_OBJECT_cw_tutorial = $(TEST_OBJECT_DIR)/variants/cw_tutorial/code_window_cw.o
TEST_VARIANT_DEFINES_cw_tutorial = -DCW_CHALLENGE_TEXT_TESTING -DCW_PROGRAM_TESTING
TEST_VARIANT_SOURCE_level_text = $(S_DIR)/level_text_lt.c
TEST_VARIANT_OBJECT_level_text = $(TEST_OBJECT_DIR)/variants/level_text/level_text_lt.o
TEST_VARIANT_DEFINES_level_text = -DLEVEL_TEXT_TESTING
TEST_VARIANT_SOURCE_preferences = $(S_DIR)/storage/preferences_pf.c
TEST_VARIANT_OBJECT_preferences = $(TEST_OBJECT_DIR)/variants/preferences/preferences_pf.o
TEST_VARIANT_DEFINES_preferences = -DPREFERENCES_TESTING
TEST_VARIANTS = tr_tutorial trv_review tx_styled tx_tutorial cw_program cw_tutorial level_text preferences
TEST_VARIANT_OBJECTS = $(foreach variant,$(TEST_VARIANTS),$(TEST_VARIANT_OBJECT_$(variant)))
TEST_DEPFILES = $(TEST_COMMON_OBJECTS:.o=.d) $(TEST_SOURCE_OBJECTS:.o=.d) $(TEST_VARIANT_OBJECTS:.o=.d)
.SECONDARY: $(TEST_DEPFILES)

define TEST_VARIANT_RULE
$(TEST_VARIANT_OBJECT_$(1)): $(TEST_VARIANT_SOURCE_$(1)) $(patsubst %.o,%.d,$(TEST_VARIANT_OBJECT_$(1))) Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $$(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) $(TEST_VARIANT_DEFINES_$(1)) -MMD -MP -MF $$(@:.o=.d) -MT $$@ -c $$< -o $$@
$(patsubst %.o,%.d,$(TEST_VARIANT_OBJECT_$(1))): $(TEST_VARIANT_SOURCE_$(1)) Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $$(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) $(TEST_VARIANT_DEFINES_$(1)) -MM -MP -MT $(TEST_VARIANT_OBJECT_$(1)) -MF $$@ $$<
endef

$(foreach variant,$(TEST_VARIANTS),$(eval $(call TEST_VARIANT_RULE,$(variant))))

$(TEST_OBJECT_DIR)/source/%.d: $(S_DIR)/%.c Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) -MM -MP -MT $(patsubst %.d,%.o,$@) -MF $@ $<

$(TEST_OBJECT_DIR)/source/%.o: $(S_DIR)/%.c $(TEST_OBJECT_DIR)/source/%.d Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

$(TEST_OBJECT_DIR)/tests/%.d: tests/%.c Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) $(TEST_DEFINES_$(patsubst %_test,%,$(notdir $*))) -MM -MP -MT $(patsubst %.d,%.o,$@) -MF $@ $<

$(TEST_OBJECT_DIR)/tests/%.o: tests/%.c $(TEST_OBJECT_DIR)/tests/%.d Makefile | $(TEST_BUILD_DIR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(TEST_COMPILE_INCLUDES) $(TEST_DEFINES_$(patsubst %_test,%,$(notdir $*))) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

test_variant_sources = $(foreach variant,$(TEST_VARIANTS_$(1)),$(TEST_VARIANT_SOURCE_$(variant)))
test_variant_objects = $(foreach variant,$(TEST_VARIANTS_$(1)),$(TEST_VARIANT_OBJECT_$(variant)))
test_production_objects = $(if $(filter yes,$(TEST_EXPLICIT_$(1))),\
	$(call test_source_objects,$(TEST_ONLY_$(1))),\
	$(filter-out $(call test_source_objects,$(TEST_EXCLUDE_$(1)) $(call test_variant_sources,$(1))),$(TEST_COMMON_OBJECTS))) \
	$(call test_variant_objects,$(1))

# Explicit inclusions and link doubles must not duplicate their production TU.
TEST_EXCLUDE_run_result_render_order = $(S_DIR)/stages.c $(S_DIR)/levels_lv.c $(S_DIR)/ui/run_result_rr.c
TEST_EXCLUDE_registers_highlight_geometry = $(S_DIR)/registers_rg.c
TEST_EXCLUDE_register_selection_hit = $(S_DIR)/registers_rg.c
TEST_EXCLUDE_tutorial_arrow_animation = $(S_DIR)/arrow_ar.c $(S_DIR)/tutorial_tr.c
TEST_EXCLUDE_text_box_layout = $(S_DIR)/text_tx.c $(S_DIR)/ui/run_result_rr.c
TEST_EXCLUDE_io_rail_geometry = $(S_DIR)/game_mechanics_mc.c
TEST_EXCLUDE_conditional_jump_commit = $(S_DIR)/game_mechanics_mc.c
TEST_EXCLUDE_execution_arrow_geometry = $(S_DIR)/arrow_ar.c
TEST_EXCLUDE_buffer_label_layout = $(S_DIR)/buffers_bf.c
TEST_EXCLUDE_sector_completion_navigation = $(S_DIR)/stages.c $(S_DIR)/storage/save_sv.c
TEST_EXCLUDE_tutorial_review_stage = $(S_DIR)/stages.c $(S_DIR)/stage_buttons_sb.c
TEST_EXCLUDE_tutorial_execution = $(S_DIR)/stages.c $(S_DIR)/stage_buttons_sb.c $(S_DIR)/level_config.c
TEST_EXCLUDE_operand_change_selection = $(S_DIR)/stages.c $(S_DIR)/code_window_cw.c
TEST_EXCLUDE_level_hover_layout = $(S_DIR)/ui/screens/select_level_sl.c
TEST_EXCLUDE_automatic_jump_label = $(S_DIR)/stages.c $(S_DIR)/code_window_cw.c
TEST_EXCLUDE_code_line_clone = $(S_DIR)/stages.c $(S_DIR)/code_window_cw.c $(S_DIR)/code_edit_ce.c
TEST_EXCLUDE_escape_menu_localization = $(S_DIR)/ui/escape_menu_em.c
TEST_EXCLUDE_utf8_text = $(S_DIR)/text_tx.c $(S_DIR)/ui/screens/screen_common_sc.c
TEST_EXCLUDE_sector_selection_layout = $(S_DIR)/ui/screens/select_sector_ss.c
TEST_EXCLUDE_reset_menu_localization = $(S_DIR)/ui/rest_menu_rm.c
TEST_EXCLUDE_architecture_heading_localization = $(S_DIR)/registers_rg.c $(S_DIR)/immediates_im.c $(S_DIR)/instruction_window_iw.c $(S_DIR)/arrow_ar.c
TEST_EXCLUDE_language_preference_integration = $(S_DIR)/ui/escape_menu_em.c $(S_DIR)/storage/save_sv.c $(S_DIR)/ui/screens/select_player_sp.c

TEST_EXPLICIT_code_layout_cly = yes
TEST_ONLY_code_layout_cly = $(S_DIR)/code_layout_cly.c
TEST_EXPLICIT_code_program_cp = yes
TEST_ONLY_code_program_cp = $(S_DIR)/code_program_cp.c $(S_DIR)/list.c
TEST_EXPLICIT_control_flow_cf = yes
TEST_ONLY_control_flow_cf = $(S_DIR)/control_flow_cf.c $(S_DIR)/code_program_cp.c $(S_DIR)/list.c
TEST_EXPLICIT_execution_context_ec = yes
TEST_ONLY_execution_context_ec = $(S_DIR)/gameplay/execution_context_ec.c $(S_DIR)/code_program_cp.c $(S_DIR)/list.c
TEST_EXPLICIT_headless_execution_hx = yes
TEST_ONLY_headless_execution_hx = $(S_DIR)/gameplay/headless_execution_hx.c $(S_DIR)/gameplay/execution_context_ec.c $(S_DIR)/gameplay/instruction_semantics_sm.c $(S_DIR)/control_flow_cf.c $(S_DIR)/code_program_cp.c $(S_DIR)/list.c
TEST_EXPLICIT_value_box_transport = yes
TEST_ONLY_value_box_transport = $(S_DIR)/ui/value_box_vb.c $(S_DIR)/dimensions_dm.c
TEST_EXPLICIT_value_box_layout = yes
TEST_ONLY_value_box_layout = $(S_DIR)/ui/value_box_vb.c
TEST_EXPLICIT_code_interaction_ci = yes
TEST_ONLY_code_interaction_ci = $(S_DIR)/code_interaction_ci.c
TEST_EXPLICIT_localization = yes
TEST_ONLY_localization = $(S_DIR)/utf8_u8.c
TEST_EXPLICIT_instruction_feedback_modal = yes
TEST_EXPLICIT_utf8_validation = yes
TEST_ONLY_utf8_validation = $(S_DIR)/utf8_u8.c
TEST_EXPLICIT_preferences_pf = yes
TEST_ONLY_preferences_pf = $(S_DIR)/localization_l10n.c $(S_DIR)/utf8_u8.c
TEST_EXPLICIT_localization_validate = yes
TEST_ONLY_localization_validate = $(S_DIR)/localization_l10n.c $(S_DIR)/gameplay/operand_feedback_of.c $(S_DIR)/level_text_lt.c $(S_DIR)/utf8_u8.c

TEST_DEFINES_highlight_animation_sync = -DTR_TUTORIAL_TESTING -DCW_PROGRAM_TESTING
TEST_DEFINES_tutorial_arrow_animation = -DTR_TUTORIAL_TESTING
TEST_DEFINES_tutorial_review_stage = -DTR_TUTORIAL_TESTING -DTRV_TESTING
TEST_DEFINES_tutorial_text = -DTR_TUTORIAL_TESTING -DTRV_TESTING -DTX_STYLED_TEXT_TESTING -DTX_GLOBAL_MSG_TESTING -DCW_CHALLENGE_TEXT_TESTING -DCW_PROGRAM_TESTING
TEST_DEFINES_operand_change_selection = -DCW_PROGRAM_TESTING
TEST_DEFINES_operand_highlights = -DTR_TUTORIAL_TESTING
TEST_DEFINES_level_config_hover = -DLEVEL_TEXT_TESTING
TEST_DEFINES_level_hover_layout = -DTX_STYLED_TEXT_TESTING
TEST_DEFINES_automatic_jump_label = -DCW_PROGRAM_TESTING
TEST_DEFINES_utf8_text = -DTX_STYLED_TEXT_TESTING
TEST_DEFINES_preferences_pf = -DPREFERENCES_TESTING
TEST_DEFINES_language_preference_integration = -DPREFERENCES_TESTING

TEST_VARIANTS_operand_highlights = tr_tutorial
TEST_VARIANTS_highlight_animation_sync = tr_tutorial cw_program
TEST_VARIANTS_tutorial_review_stage = tr_tutorial trv_review
TEST_VARIANTS_tutorial_text = tr_tutorial trv_review tx_tutorial cw_tutorial
TEST_VARIANTS_level_config_hover = level_text
TEST_VARIANTS_level_hover_layout = tx_styled
TEST_VARIANTS_preferences_pf = preferences
TEST_VARIANTS_language_preference_integration = preferences

TEST_SDL_LINK = modal_pointer_capture run_result_render_order registers_highlight_geometry register_selection_hit \
	highlight_animation_sync tutorial_arrow_animation text_box_layout value_box_transport io_rail_geometry execution_arrow_geometry \
	conditional_jump_commit buffer_label_layout sector_completion_navigation tutorial_review_stage tutorial_execution tutorial_text \
	operand_change_selection operand_highlights level_config_hover level_hover_layout display_resize drawing_outline \
	code_layout_cly code_edit_ce automatic_jump_label code_renderer_cr code_line_clone operand_feedback instruction_feedback_modal \
	escape_menu_localization utf8_text sector_selection_layout reset_menu_localization \
	architecture_heading_localization language_preference_integration win_condition
TEST_SDL_LINK_FLAGS = $(SDL_LINK) -Wl,-rpath,/Library/Frameworks
test_sdl_link_flags = $(if $(filter $(1),$(TEST_SDL_LINK)),$(TEST_SDL_LINK_FLAGS))
TEST_RUNNER_TARGET_localization = test-localization-parser

TEST_NAMES := $(sort $(TEST_NAMES))
$(foreach name,$(TEST_NAMES),$(eval $(TEST_BUILD_DIR)/$(name)_test: $(TEST_OBJECT_DIR)/tests/$(name)_test.o $(call test_production_objects,$(name)) Makefile | $(TEST_BUILD_DIR)))

define TEST_RUNNER_RULE
.PHONY: $(if $(TEST_RUNNER_TARGET_$(1)),$(TEST_RUNNER_TARGET_$(1)),test-$(subst _,-,$(1)))
$(if $(TEST_RUNNER_TARGET_$(1)),$(TEST_RUNNER_TARGET_$(1)),test-$(subst _,-,$(1))): $(TEST_BUILD_DIR)/$(1)_test test-assets
	@./"$(TEST_BUILD_DIR)/$(1)_test"
endef

$(foreach name,$(TEST_NAMES),$(eval $(call TEST_RUNNER_RULE,$(name))))

$(TEST_BUILD_DIR)/%_test:
	$(CC) $(CFLAGS) $< $(call test_production_objects,$*) -o $@ $(SDL_INCLUDES) \
	    $(call test_sdl_link_flags,$*)

$(LOCALIZATION_VALIDATE_EXEC): $(TEST_OBJECT_DIR)/tests/localization_validate.o $(call test_production_objects,localization_validate) Makefile | $(TEST_BUILD_DIR)
	$(CC) $(CFLAGS) $< $(call test_production_objects,localization_validate) -o $@ $(SDL_INCLUDES) -F$(FRAMEWORK_DIR)

TEST_FAST_EXECS = $(UTF8_VALIDATION_TEST_EXEC) $(LOCALIZATION_TEST_EXEC) $(PREFERENCES_PF_TEST_EXEC) \
	$(CODE_PROGRAM_CP_TEST_EXEC) $(CODE_INTERACTION_CI_TEST_EXEC) $(CODE_LAYOUT_CLY_TEST_EXEC) $(CONTROL_FLOW_CF_TEST_EXEC)
TEST_CODE_EXECS = $(CODE_PROGRAM_CP_TEST_EXEC) $(CODE_EDIT_CE_TEST_EXEC) $(CODE_INTERACTION_CI_TEST_EXEC) \
	$(CODE_LAYOUT_CLY_TEST_EXEC) $(CONTROL_FLOW_CF_TEST_EXEC) $(AUTOMATIC_JUMP_LABEL_TEST_EXEC) \
	$(CODE_RENDERER_CR_TEST_EXEC) $(CODE_LINE_CLONE_TEST_EXEC) $(OPERAND_CHANGE_SELECTION_TEST_EXEC)
TEST_EXECUTION_EXECS = $(CODE_PROGRAM_CP_TEST_EXEC) $(CONTROL_FLOW_CF_TEST_EXEC) $(EXECUTION_CONTEXT_EC_TEST_EXEC) $(HEADLESS_EXECUTION_HX_TEST_EXEC) $(RUN_RESULT_RENDER_ORDER_TEST_EXEC) \
	$(VALUE_BOX_TRANSPORT_TEST_EXEC) $(IO_RAIL_GEOMETRY_TEST_EXEC) $(EXECUTION_ARROW_GEOMETRY_TEST_EXEC) \
	$(CONDITIONAL_JUMP_COMMIT_TEST_EXEC) \
	$(SECTOR_COMPLETION_NAVIGATION_TEST_EXEC) $(AUTOMATIC_JUMP_LABEL_TEST_EXEC) $(HIGHLIGHT_ANIMATION_SYNC_TEST_EXEC) \
	$(WIN_CONDITION_TEST_EXEC)
TEST_TUTORIAL_EXECS = $(TUTORIAL_TEXT_TEST_EXEC) $(TUTORIAL_EXECUTION_TEST_EXEC) $(TUTORIAL_REVIEW_STAGE_TEST_EXEC) \
	$(TUTORIAL_ARROW_ANIMATION_TEST_EXEC) $(OPERAND_HIGHLIGHTS_TEST_EXEC) $(HIGHLIGHT_ANIMATION_SYNC_TEST_EXEC)
TEST_LEVELS_EXECS = $(LEVEL_CONFIG_HOVER_TEST_EXEC) $(LEVEL_HOVER_LAYOUT_TEST_EXEC) \
	$(SECTOR_COMPLETION_NAVIGATION_TEST_EXEC) $(SECTOR_SELECTION_LAYOUT_TEST_EXEC) \
	$(TUTORIAL_EXECUTION_TEST_EXEC) $(TUTORIAL_TEXT_TEST_EXEC) $(WIN_CONDITION_TEST_EXEC)
TEST_UI_EXECS = $(BUFFER_LABEL_LAYOUT_TEST_EXEC) $(DISPLAY_RESIZE_TEST_EXEC) $(DRAWING_OUTLINE_TEST_EXEC) \
	$(EXECUTION_ARROW_GEOMETRY_TEST_EXEC) $(HIGHLIGHT_ANIMATION_SYNC_TEST_EXEC) \
	$(INSTRUCTION_FEEDBACK_MODAL_TEST_EXEC) $(MODAL_POINTER_CAPTURE_TEST_EXEC) \
	$(REGISTERS_HIGHLIGHT_GEOMETRY_TEST_EXEC) $(REGISTER_SELECTION_HIT_TEST_EXEC) \
	$(RUN_RESULT_RENDER_ORDER_TEST_EXEC) $(SECTOR_SELECTION_LAYOUT_TEST_EXEC) \
	$(TEXT_BOX_LAYOUT_TEST_EXEC) $(VALUE_BOX_TRANSPORT_TEST_EXEC) \
	$(VALUE_BOX_LAYOUT_TEST_EXEC) $(LEVEL_HOVER_LAYOUT_TEST_EXEC)
TEST_LOCALIZATION_EXECS = $(ARCHITECTURE_HEADING_LOCALIZATION_TEST_EXEC) $(ESCAPE_MENU_LOCALIZATION_TEST_EXEC) \
	$(LOCALIZATION_TEST_EXEC) $(LANGUAGE_PREFERENCE_INTEGRATION_TEST_EXEC) $(PREFERENCES_PF_TEST_EXEC) \
	$(RESET_MENU_LOCALIZATION_TEST_EXEC) $(UTF8_TEXT_TEST_EXEC) $(UTF8_VALIDATION_TEST_EXEC)
TEST_CONTENT_EXECS = $(LEVEL_CONFIG_HOVER_TEST_EXEC) $(TUTORIAL_TEXT_TEST_EXEC) \
	$(OPERAND_FEEDBACK_TEST_EXEC) $(LOCALIZATION_VALIDATE_EXEC)

.PHONY: test test-fast test-code test-execution test-tutorial test-levels test-ui test-localization test-content \
	test-full test-build test-run test-headless test-sanitize

test-build: $(TEST_EXECS) $(LOCALIZATION_VALIDATE_EXEC)

test-run: test-assets
	@set -e; for binary in $(foreach binary,$(TEST_EXECS),"$(binary)"); do \
		printf '==> %s\n' "$$binary"; \
		"$$binary"; \
	done
	@./"$(LOCALIZATION_VALIDATE_EXEC)" data/locales/en.cfg data/locales/es.cfg data/levels

test-full: test-build
	$(MAKE) test-run

test: test-full

test-fast: test-assets $(TEST_FAST_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_FAST_EXECS),"$(binary)"); do "$$binary"; done

test-code: test-assets $(TEST_CODE_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_CODE_EXECS),"$(binary)"); do "$$binary"; done

test-execution: test-assets $(TEST_EXECUTION_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_EXECUTION_EXECS),"$(binary)"); do "$$binary"; done

test-tutorial: test-assets $(TEST_TUTORIAL_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_TUTORIAL_EXECS),"$(binary)"); do "$$binary"; done

test-levels: test-assets $(TEST_LEVELS_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_LEVELS_EXECS),"$(binary)"); do "$$binary"; done

test-ui: test-assets $(TEST_UI_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_UI_EXECS),"$(binary)"); do "$$binary"; done

test-localization: test-assets $(TEST_LOCALIZATION_EXECS)
	@set -e; for binary in $(foreach binary,$(TEST_LOCALIZATION_EXECS),"$(binary)"); do "$$binary"; done

test-content: test-assets $(TEST_CONTENT_EXECS)
	@set -e; \
	"$(LEVEL_CONFIG_HOVER_TEST_EXEC)"; \
	"$(TUTORIAL_TEXT_TEST_EXEC)"; \
	"$(OPERAND_FEEDBACK_TEST_EXEC)"; \
	./"$(LOCALIZATION_VALIDATE_EXEC)" data/locales/en.cfg data/locales/es.cfg data/levels

-include $(wildcard $(TEST_DEPFILES))

############################
# App bundle target
############################

app: build
	@echo "Creating app bundle..."
	mkdir -p $(APP_MACOS) $(APP_FRAMEWORKS) $(APP_RESOURCES)

	@echo "Copying app icon..."
	cp $(APP_ICON) $(APP_RESOURCES)/

	@echo "Copying resource directories..."
	for dir in $(DATA_DIRS); do \
	if [ -d $$dir ]; then \
 	cp -R $$dir $(APP_RESOURCES)/ ; \
 	fi \
	done

	@echo "Copying executable..."
	cp $(EXEC) $(APP_MACOS)/$(APP_NAME)

	@echo "Copying SDL frameworks..."
	for fw in $(SDL_FRAMEWORKS); do \
	    cp -R $(FRAMEWORK_DIR)/$$fw $(APP_FRAMEWORKS)/ ; \
	done

	@echo "Fixing framework paths..."
	install_name_tool -add_rpath "@executable_path/../Frameworks" \
	    $(APP_MACOS)/$(APP_NAME)

	install_name_tool -change \
	$(FRAMEWORK_DIR)/SDL2.framework/SDL2 \
	@executable_path/../Frameworks/SDL2.framework/SDL2 \
	$(APP_MACOS)/$(APP_NAME)

	install_name_tool -change \
	$(FRAMEWORK_DIR)/SDL2_image.framework/SDL2_image \
	@executable_path/../Frameworks/SDL2_image.framework/SDL2_image \
	$(APP_MACOS)/$(APP_NAME)

	install_name_tool -change \
	$(FRAMEWORK_DIR)/SDL2_ttf.framework/SDL2_ttf \
	@executable_path/../Frameworks/SDL2_ttf.framework/SDL2_ttf \
	$(APP_MACOS)/$(APP_NAME)

	install_name_tool -change \
	$(FRAMEWORK_DIR)/SDL2_mixer.framework/SDL2_mixer \
	@executable_path/../Frameworks/SDL2_mixer.framework/SDL2_mixer \
	$(APP_MACOS)/$(APP_NAME)

	@echo "Writing Info.plist..."
	printf '%s\n' \
	'<?xml version="1.0" encoding="UTF-8"?>' \
	'<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"' \
	'"http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
	'<plist version="1.0">' \
	'<dict>' \
	'  <key>CFBundleExecutable</key>' \
	'  <string>$(APP_NAME)</string>' \
	'  <key>CFBundleIdentifier</key>' \
	'  <string>edu.yourname.$(APP_NAME)</string>' \
	'  <key>CFBundleName</key>' \
	'  <string>$(APP_NAME)</string>' \
	'  <key>CFBundleIconFile</key>' \
	'  <string>icon</string>' \
	'  <key>CFBundlePackageType</key>' \
	'  <string>APPL</string>' \
	'</dict>' \
	'</plist>' \
	> $(APP_CONTENTS)/Info.plist

	@echo "App bundle created: $(APP_BUNDLE)"

	@echo "Signing app bundle..."
	codesign --deep --force --sign - $(APP_BUNDLE)

	@echo "Removing quarantine attribute..."
	xattr -dr com.apple.quarantine $(APP_BUNDLE)

############################
# Clean
############################

.PHONY: clean-preview check-clean test-headless test-sanitize analyze format-check check-infrastructure verify

clean-preview:
	ruby scripts/clean_artifacts.rb --preview

check-clean:
	ruby scripts/clean_artifacts.rb --check

clean:
	ruby scripts/clean_artifacts.rb --execute

test-headless:
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(MAKE) test

test-sanitize:
	mkdir -p build/sanitize
	$(MAKE) -B all EXEC=build/sanitize/assemblyArchitect CFLAGS='-g -O1 -Isource -fsanitize=address,undefined -fno-omit-frame-pointer'
	ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(MAKE) test TEST_BUILD_DIR=build/sanitize/tests CFLAGS='-g -O1 -Isource -fsanitize=address,undefined -fno-omit-frame-pointer'

analyze:
	@set -e; for source in $(S_FILES); do \
		printf 'Analyzing %s\n' "$$source"; \
		$(CC) --analyze $(CFLAGS) $(SDL_INCLUDES) -F$(FRAMEWORK_DIR) \
			-Xanalyzer -analyzer-werror -Xanalyzer -analyzer-output=text "$$source" -o /dev/null; \
	done

format-check:
	ruby scripts/check_format.rb

check-infrastructure: check-clean
	ruby scripts/check_infrastructure.rb

verify: check-infrastructure format-check all test
