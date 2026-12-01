#ifndef TEST_PRODUCTION_FONT_H
#define TEST_PRODUCTION_FONT_H

#include <limits.h>
#include <stdio.h>

#include "aux.h"
#include "sdl_config.h"

static TTF_Font *test_open_production_font(void)
{
	char path[PATH_MAX];
	ax_get_resource_path(path, sizeof(path), sdl_production_font_resource);
	TTF_Font *font = TTF_OpenFont(path, sdl_production_font_point_size);
	if (font == NULL) {
		fprintf(stderr, "Could not load production font '%s' at '%s': %s\n",
		        sdl_production_font_resource, path, TTF_GetError());
	}
	return font;
}

#endif
