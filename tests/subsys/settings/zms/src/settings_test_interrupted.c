/*
 * SPDX-FileCopyrightText: Copyright The Zephyr Project Contributors
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include <zephyr/kvss/zms.h>
#include <zephyr/sys/hash_function.h>

#include <settings/settings_zms.h>
#include <settings_priv.h>
#include "settings_test.h"

int settings_backend_init(void);

static const char *const keys[] = {"reset/a", "reset/b", "reset/c"};

static struct zms_fs *fs;
static uint32_t loaded;

static int count_loaded(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
			void *param)
{
	loaded++;
	return 0;
}

static uint32_t name_id(const char *name)
{
	return ZMS_NAME_ID_FROM_HASH((sys_hash32(name, strlen(name)) & ZMS_HASH_MASK));
}

/* Mount the storage and read the linked list again, as after a reset */
static void remount(void)
{
	config_wipe_srcs();
	zassert_ok(settings_backend_init());
	zassert_ok(settings_storage_get((void **)&fs));
}

static void save(const char *name)
{
	const uint8_t value = 1;

	zassert_ok(settings_save_one(name, &value, sizeof(value)));
}

/* All the keys must be in the linked list, and only once */
static void check_all_stored(void)
{
	struct settings_hash_linked_list node;
	uint32_t id = ZMS_LL_HEAD_HASH_ID;
	uint32_t count = 0;

	do {
		zassert_equal(zms_read(fs, id, &node, sizeof(node)), sizeof(node));
		id = node.next_hash;
		count++;
		/* The list also has a head */
		zassert_true(count <= ARRAY_SIZE(keys) + 1, "node %#x is linked again", id);
	} while (id != 0);

	remount();
	loaded = 0;
	zassert_ok(settings_load_subtree_direct("reset", count_loaded, NULL));
	zassert_equal(loaded, ARRAY_SIZE(keys), "%u settings loaded", loaded);
}

/* Reset before the name of the last setting is written */
ZTEST(settings_zms_interrupted, test_save_before_name)
{
	zassert_ok(zms_delete(fs, name_id(keys[2])));

	remount();
	save(keys[2]);
	check_all_stored();
}

/* Reset before the last setting is linked to the one before it */
ZTEST(settings_zms_interrupted, test_save_before_link)
{
	struct settings_hash_linked_list node;
	uint32_t prev = ZMS_LL_NODE_FROM_NAME_ID(name_id(keys[1]));

	zassert_ok(zms_delete(fs, name_id(keys[2])));
	zassert_equal(zms_read(fs, prev, &node, sizeof(node)), sizeof(node));
	node.next_hash = 0;
	zassert_equal(zms_write(fs, prev, &node, sizeof(node)), sizeof(node));

	remount();
	save(keys[2]);
	check_all_stored();
}

/* Reset after a delete has only removed the name, the setting is not the last one */
ZTEST(settings_zms_interrupted, test_delete_after_name)
{
	zassert_ok(zms_delete(fs, name_id(keys[1])));

	remount();
	save(keys[1]);
	check_all_stored();
}

static void interrupted_before(void *fixture)
{
	remount();
	zassert_ok(zms_clear(fs));
	remount();
	ARRAY_FOR_EACH(keys, i) {
		save(keys[i]);
	}
}

ZTEST_SUITE(settings_zms_interrupted, NULL, NULL, interrupted_before, NULL, NULL);
