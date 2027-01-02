/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Count the comparisons in Mono's table of type objects
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

/* typetable.sh cuts the tested functions out of the Mono source */
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>

typedef int gint32; typedef unsigned guint, guint32; typedef int gboolean; typedef size_t gsize; typedef const void *gconstpointer;
enum { MONO_TYPE_PTR = 0xf, MONO_TYPE_VALUETYPE = 0x11, MONO_TYPE_CLASS, MONO_TYPE_VAR, MONO_TYPE_ARRAY, MONO_TYPE_GENERICINST, MONO_TYPE_SZARRAY = 0x1d, MONO_TYPE_MVAR = 0x1e };
typedef struct { gboolean dynamic; char padding[2000]; } MonoImage;
typedef struct MonoClass MonoClass; typedef struct MonoType MonoType; typedef struct { MonoClass *eklass; } MonoArrayType;
struct MonoType { union { MonoClass *klass; MonoType *type; MonoArrayType *array; void *generic_class, *generic_param; } data; int type, byref; };
struct MonoClass { const char *name; MonoImage *image; guint32 type_token; MonoType byval_arg; };
typedef struct MonoObject MonoObject; typedef guint (*GHashFunc)(gconstpointer); typedef gboolean (*GEqualFunc)(gconstpointer, gconstpointer);
typedef struct { GHashFunc hash_func; GEqualFunc key_equal_func; MonoObject **keys; int table_size; } MonoGHashTable;
#define m_class_get_image(klass) ((klass)->image)
#define m_class_get_name(klass) ((klass)->name)
#define m_class_get_type_token(klass) ((klass)->type_token)
#define m_class_get_byval_arg(klass) (&(klass)->byval_arg)
#define image_is_dynamic(image) ((image)->dynamic)
#define mono_generic_class_hash(x) 1
#define mono_metadata_generic_param_hash(x) 2
#define UnlockedRead(x) (*(x))
#define UnlockedWrite(x, v) (*(x) = (v))
static gint32 mono_g_hash_table_max_chain_length;

#include "typetable-functions.h"

#define IMAGES 40
#define CLASSES 100
#define SLOTS 7001
static MonoImage images[IMAGES];
static MonoClass classes[IMAGES][CLASSES];
static MonoObject *keys[SLOTS];
static long comparisons;
static int checks, failures;

static gboolean equal (gconstpointer a, gconstpointer b) { comparisons++; return a == b; }
static guint hash (MonoType *type) { return ((GHashFunc)TABLE_HASH) (type); }
static void check (const char *name, int ok) { checks++; failures += !ok; printf ("%s %s\n", ok ? "ok  " : "FAIL", name); }

int main (void)
{
	MonoGHashTable table = { (GHashFunc)TABLE_HASH, equal, keys, SLOTS };
	MonoClass other, runtime;
	MonoType type;
	MonoImage dynamic = { 1 };
	int i, j;

	for (i = 0; i < IMAGES; i++)
		for (j = 0; j < CLASSES; j++) {
			MonoClass *klass = &classes[i][j];
			klass->name = "<>c"; klass->image = &images[i]; klass->type_token = 0x02000000 + 2 + 7 * j;
			klass->byval_arg.type = MONO_TYPE_CLASS; klass->byval_arg.data.klass = klass;
			keys[mono_g_hash_table_find_slot (&table, (MonoObject *)&klass->byval_arg)] = (MonoObject *)&klass->byval_arg;
		}
	comparisons = 0;
	for (i = 0, failures = 0; i < IMAGES; i++)
		for (j = 0; j < CLASSES; j++)
			failures += keys[mono_g_hash_table_find_slot (&table, (MonoObject *)&classes[i][j].byval_arg)] != (MonoObject *)&classes[i][j].byval_arg;
	i = failures; failures = 0;
	check ("every class is found", i == 0);
	printf ("     %ld comparisons for %d lookups, longest row %d\n", comparisons, IMAGES * CLASSES, mono_g_hash_table_max_chain_length);
	check ("classes with one name need at most 8 comparisons on average", comparisons <= 8L * IMAGES * CLASSES);

	/* an instance of a generic type is another class with the same name, image and token */
	other = classes[3][5];
	type.type = MONO_TYPE_CLASS; type.byref = 0; type.data.klass = &other;
	check ("a generic type and its instance get one value", hash (&type) == hash (&classes[3][5].byval_arg));
	type.byref = 1;
	check ("a reference to the class gets another value", hash (&type) != hash (&classes[3][5].byval_arg));

	runtime = other; runtime.image = &dynamic; runtime.type_token = 0;
	type.byref = 0; type.data.klass = &runtime; i = hash (&type);
	runtime.type_token = 0x02000009; type.type = MONO_TYPE_VALUETYPE;
	check ("a class of a dynamic image keeps its value when it becomes a value type", hash (&type) == (guint)i);

	printf ("%d checks, %d failures\n", checks, failures);
	return failures;
}
