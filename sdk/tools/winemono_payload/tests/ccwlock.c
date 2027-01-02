/*
 * PROJECT:     LiberNT Wine Mono payload
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Force two threads into the state changes of a COM wrapper in Mono
 * COPYRIGHT:   Copyright 2026 Eitan Hadar <eitanhadar4@gmail.com>
 */

/* ccwlock.sh cuts the tested functions out of cominterop.c. The second thread is a call that
 * starts inside the first one, at a stub; while the lock is held it waits for the unlock. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

typedef int gint32; typedef unsigned guint32; typedef int gboolean; typedef void *gpointer; typedef struct Object MonoObject;
typedef struct Handle { MonoObject *target; int weak, freed; } *MonoGCHandle;
typedef struct Object **MonoObjectHandle; struct Object { int dummy; };
typedef struct Table { void *key, *value; } GHashTable; typedef struct List { void *data; struct List *next; } GList;
typedef struct MonoIUnknown MonoIUnknown; typedef struct MonoClass MonoClass; typedef struct { int dummy; } MonoError;
#define FALSE 0
#define TRUE 1
#define STDCALL
#define MONO_REQ_GC_UNSAFE_MODE
#define GINT_TO_POINTER(x) ((void *)(intptr_t)(x))
#define NULL_HANDLE NULL
#define MONO_HANDLE_IS_NULL(x) (!(x) || !*(x))
#define g_new0(type, n) ((type *)calloc (n, sizeof (type)))

static int failures, depth, errors;
static int read_first; /* where the other thread comes in: after or before the handle is followed */
static void (*other_thread)(void), (*waiting)(void);
#define g_assert(x) do { if (!(x)) { printf ("     assertion: %s\n", #x); errors++; } } while (0)

static void race (void)
{
	void (*run)(void) = other_thread;
	other_thread = NULL;
	if (run && depth)
		waiting = run;
	else if (run)
		run ();
}
static void mono_cominterop_lock (void) { depth++; }
static void mono_cominterop_unlock (void)
{
	void (*run)(void) = waiting;
	if (--depth == 0 && run) {
		waiting = NULL;
		run ();
	}
}
static gint32 mono_atomic_inc_i32 (gint32 *p) { return ++*p; }
static gint32 mono_atomic_cas_i32 (gint32 *p, gint32 v, gint32 old) { gint32 now = *p; if (now == old) *p = v; return now; }
static MonoGCHandle new_handle (MonoObjectHandle o, int weak) { MonoGCHandle h = calloc (1, sizeof (*h)); h->target = *o; h->weak = weak; return h; }
static MonoObjectHandle mono_gchandle_get_target_handle (MonoGCHandle h)
{
	MonoObjectHandle result = calloc (1, sizeof (*result));
	if (read_first)
		*result = h->target;
	race ();
	if (!read_first) {
		errors += h->freed;
		*result = h->target;
	}
	return result;
}
static MonoGCHandle mono_gchandle_from_handle (MonoObjectHandle o, gboolean pinned) { return new_handle (o, 0); }
static MonoGCHandle mono_gchandle_new_weakref_from_handle (MonoObjectHandle o) { race (); return new_handle (o, 1); }
static void mono_gchandle_free_internal (MonoGCHandle h) { if (h->freed) errors++; h->freed = 1; h->target = NULL; }
static MonoObject *mono_gchandle_get_target_internal (MonoGCHandle h) { race (); if (h->freed) errors++; return h->target; }
static gboolean mono_gchandle_target_equal (MonoGCHandle h, MonoObjectHandle o) { return h->target == *o; }
static MonoClass *mono_handle_class (MonoObjectHandle o) { return NULL; }
static int mono_handle_hash (MonoObjectHandle o) { return 1; }
static void mono_object_register_finalizer_handle (MonoObjectHandle o) { }
static unsigned mono_aligned_addr_hash (const void *p) { return 0; }
static GHashTable *g_hash_table_new (unsigned (*hash)(const void *), void *equal) { return calloc (1, sizeof (GHashTable)); }
static void *g_hash_table_lookup (GHashTable *t, const void *key) { return t->value; }
static void g_hash_table_insert (GHashTable *t, void *key, void *value) { t->value = value; }
static GList *g_list_alloc (void) { return calloc (1, sizeof (GList)); }
static GList *g_list_append (GList *l, void *data) { GList *n = g_list_alloc (), *i = l; n->data = data; if (!l) return n; while (i->next) i = i->next; i->next = n; return l; }
#define g_list_next(l) ((l)->next)
static GHashTable *ccw_hash, *ccw_interface_hash;

#include "ccwlock-types.h"
#include "ccwlock-functions.h"

static struct Object object;
static MonoObject *object_pointer = &object;
static MonoCCW *ccw, *second;
static MonoCCWInterface entry;

static void addref (void) { cominterop_ccw_addref_impl (&entry); }
static void release (void) { cominterop_ccw_release_impl (&entry); }
static void exchange (void) { release (); addref (); }
static void find (void) { second = find_ccw (&object_pointer); }

static void check (const char *name, int ok)
{
	printf ("%s %s\n", ok && !errors ? "ok  " : "FAIL", name);
	failures += !ok || errors;
	errors = 0;
}

static void start (int count)
{
	ccw = g_new0 (MonoCCW, 1);
	entry.ccw = ccw;
	ccw->gc_handle = new_handle (&object_pointer, 1);
	while (count--)
		addref ();
}

int main (void)
{
	read_first = 1;
	start (1);
	other_thread = addref;
	release ();
	check ("new reference during the last release keeps the object", ccw->ref_count == 1 && !ccw->gc_handle->weak && !ccw->gc_handle->freed);

	start (0);
	other_thread = release;
	addref ();
	check ("last release during the first reference lets the object go", ccw->ref_count == 0 && ccw->gc_handle->weak && !ccw->gc_handle->freed);

	start (0);
	addref (); addref (); release ();
	check ("one thread: reference left", ccw->ref_count == 1 && !ccw->gc_handle->weak);
	release ();
	check ("one thread: no reference left", ccw->ref_count == 0 && ccw->gc_handle->weak);

	other_thread = find;
	ccw = find_ccw (&object_pointer);
	check ("two threads get the same wrapper for one object", ccw && ccw == second);
	check ("the wrapper is found again", ccw == find_ccw (&object_pointer));

	read_first = 0;
	ccw_interface_hash = calloc (1, sizeof (GHashTable));
	start (1);
	ccw_interface_hash->value = ccw;
	other_thread = exchange;
	check ("a call finds the object while the handle is exchanged", cominterop_get_ccw_object (&entry, FALSE) == &object);
	check ("the exchange happened", !other_thread && !waiting && ccw->ref_count == 1 && !ccw->gc_handle->freed);
	other_thread = exchange;
	check ("a checked pointer finds the object", cominterop_get_ccw_object (&entry, TRUE) == &object);
	other_thread = exchange;
	check ("GetObjectForIUnknown finds the object", *cominterop_get_ccw_handle (&entry, TRUE) == &object);
	other_thread = exchange;
	check ("QueryInterface finds the object", *query_target (&entry) == &object);
	other_thread = exchange;
	check ("IDispatch::Invoke finds the object", invoke_target (&entry) == &object);
	ccw_interface_hash->value = NULL;
	check ("a foreign pointer has no object", cominterop_get_ccw_object (&entry, TRUE) == NULL && cominterop_get_ccw_handle (&entry, TRUE) == NULL_HANDLE);

	printf ("13 checks, %d failures\n", failures);
	return failures;
}
