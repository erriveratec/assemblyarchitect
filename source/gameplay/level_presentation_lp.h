#ifndef LEVEL_PRESENTATION_LP_H
#define LEVEL_PRESENTATION_LP_H

#include <stdbool.h>

void lp_configure(
    bool register_hints_enabled,
    bool buffer_hints_enabled,
    bool immediate_hints_enabled,
    bool flag_boxes_visible,
    bool operand_highlights_enabled,
    bool step_controls_enabled
);

bool lp_are_register_hints_enabled(void);
bool lp_are_buffer_hints_enabled(void);
bool lp_are_immediate_hints_enabled(void);
bool lp_are_flag_boxes_visible(void);
bool lp_are_operand_highlights_enabled(void);
bool lp_are_step_controls_enabled(void);
/* Level configuration controls whether the execution row is shown when empty. */
void lp_set_controls_visible_when_empty(bool visible);
bool lp_are_controls_visible_when_empty(void);

#endif
