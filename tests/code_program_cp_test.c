#include <assert.h>
#include <stdlib.h>
#include <stdio.h>

#include "code_program_cp.h"
#include "list.h"

static void assert_list_order(List *list, void *const expected[], int count)
{
	assert(List_count(list) == count);
	ListNode *node = list->first;
	ListNode *previous = NULL;
	for (int index = 0; index < count; index++) {
		assert(node != NULL);
		assert(node->prev == previous);
		assert(node->value == expected[index]);
		if (previous != NULL) assert(previous->next == node);
		previous = node;
		node = node->next;
	}
	assert(node == NULL);
	assert(previous == list->last);
	if (count == 0) {
		assert(list->first == NULL && list->last == NULL);
	} else {
		assert(list->first->prev == NULL);
		assert(list->last->next == NULL);
	}
}

static int *new_list_value(int value)
{
	int *stored = malloc(sizeof(*stored));
	assert(stored != NULL);
	*stored = value;
	return stored;
}

static void test_list_insert_positions(void)
{
	List *list = List_create();
	assert(list != NULL);
	int *first = new_list_value(1);
	int *front = new_list_value(2);
	int *middle = new_list_value(3);
	int *end = new_list_value(4);
	int *appended = new_list_value(5);
	void *expected[6] = {first};

	List_insert_at_position(list, first, 0);
	assert_list_order(list, expected, 1);

	expected[0] = front;
	expected[1] = first;
	List_insert_at_position(list, front, 0);
	assert_list_order(list, expected, 2);

	expected[2] = end;
	List_insert_at_position(list, end, List_count(list));
	assert_list_order(list, expected, 3);

	expected[1] = middle;
	expected[2] = first;
	expected[3] = end;
	List_insert_at_position(list, middle, 1);
	assert_list_order(list, expected, 4);

	expected[4] = appended;
	List_insert_at_position(list, appended, List_count(list));
	assert_list_order(list, expected, 5);

	expected[5] = NULL;
	List_insert_at_position(list, NULL, List_count(list));
	assert_list_order(list, expected, 6);

	List_insert_at_position(list, front, -1);
	assert_list_order(list, expected, 6);
	List_insert_at_position(list, front, List_count(list) + 1);
	assert_list_order(list, expected, 6);

	assert(List_shift(list) == front);
	void *after_shift[] = {middle, first, end, appended, NULL};
	assert_list_order(list, after_shift, 5);
	free(front);
	assert(List_pop(list) == NULL);
	void *after_pop[] = {middle, first, end, appended};
	assert_list_order(list, after_pop, 4);

	ListNode *removed_node = list->first->next;
	assert(List_remove(list, removed_node) == first);
	free(first);
	void *after_remove[] = {middle, end, appended};
	assert_list_order(list, after_remove, 3);
	List_clear_destroy(list);

	List *one_element = List_create();
	assert(one_element != NULL);
	int *single = new_list_value(6);
	int *single_append = new_list_value(7);
	void *single_expected[2] = {single};
	List_insert_at_position(one_element, single, 0);
	assert_list_order(one_element, single_expected, 1);
	single_expected[1] = single_append;
	List_insert_at_position(
		one_element, single_append, List_count(one_element));
	assert_list_order(one_element, single_expected, 2);
	List_clear_destroy(one_element);
}

static void destroy_line(code_line_t *line)
{
	free(line);
}

static code_line_t *new_line(void)
{
	return (code_line_t *)malloc(sizeof(int));
}

int main(void)
{
	test_list_insert_positions();

	code_program_t *program = cp_create(destroy_line);
	assert(program != NULL);
	code_line_t *first = new_line();
	code_line_t *second = new_line();
	code_line_t *third = new_line();
	assert(first != NULL && second != NULL && third != NULL);
	assert(cp_insert(program, 0, first) == CP_OK);
	assert(cp_insert(program, 1, second) == CP_OK);
	assert(cp_insert(program, 1, third) == CP_OK);
	assert(cp_count(program) == 3);
	assert(cp_get(program, 0) == first);
	assert(cp_get(program, 1) == third);
	assert(cp_get(program, 2) == second);
	assert(cp_index_of(program, second) == 2);
	assert(cp_contains(program, third));
	cp_iterator_t iterator = {0};
	assert(cp_iterator_next(program, &iterator) == first);
	assert(cp_iterator_next(program, &iterator) == third);
	assert(cp_iterator_next(program, &iterator) == second);
	assert(cp_iterator_next(program, &iterator) == NULL);
	assert(cp_insert(program, 2, third) == CP_DUPLICATE_LINE);
	code_line_t *unaccepted = new_line();
	assert(unaccepted != NULL);
	assert(cp_insert(program, 4, unaccepted) == CP_OUT_OF_RANGE);
	destroy_line(unaccepted);
	assert(cp_move(program, 0, 2) == CP_OK);
	assert(cp_get(program, 0) == third);
	assert(cp_get(program, 1) == second);
	assert(cp_get(program, 2) == first);
	assert(cp_move(program, 2, 0) == CP_OK);
	assert(cp_get(program, 0) == first);
	code_line_t *removed = NULL;
	assert(cp_remove(program, 2, &removed) == CP_OK);
	assert(removed == second && !cp_contains(program, second));
	destroy_line(removed);
	assert(cp_remove(program, 0, &removed) == CP_OK);
	destroy_line(removed);
	cp_clear(program);
	assert(cp_count(program) == 0);
	cp_destroy(program);
	puts("code program tests passed");
	return 0;
}
