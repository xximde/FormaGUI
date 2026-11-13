/* FORMA STUDIO — синтетические данные: записи workspace и журнал activity. */
#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *const FS_STATUS_NAMES[WS_STATUS_COUNT] = {
	"HEALTHY", "DEGRADED", "OFFLINE", "SYNCING"
};

const char *const FS_CATEGORY_NAMES[FS_CAT_COUNT] = {
	"Core", "Edge", "Storage", "Client"
};

const char *const FS_SEVERITY_NAMES[ACT_SEV_COUNT] = {
	"INFO", "OK", "WARNING", "ERROR"
};

static const char *const REGION_NAMES[] = { "eu-1", "us-2", "ap-3", "eu-4" };
static const char *const VERB_HEALTHY[] = { "heartbeat ok", "probe ok", "metrics flushed" };
static const char *const NOUN_A[] = { "atlas", "beacon", "cobalt", "drift", "ember",
	"flint", "gale", "harbor", "ion", "juniper", "kite", "lumen" };
static const char *const NOUN_B[] = { "cache", "gateway", "index", "queue", "relay",
	"shard", "socket", "stream", "worker", "buffer" };

/* Детерминированный LCG — состав данных стабилен между запусками. */
static uint32_t rng_state = 0x5EEDC0DE;
static uint32_t rng_next(void)
{
	rng_state = rng_state * 1664525u + 1013904223u;
	return rng_state >> 8;
}

void fs_data_init(FsWorkspace *ws, FsActivity *act)
{
	memset(ws, 0, sizeof(*ws));
	memset(act, 0, sizeof(*act));
	ws->filter_category = FS_CAT_COUNT;
	ws->filter_status = WS_STATUS_COUNT;
	act->filter_severity = ACT_SEV_COUNT;
	ws->next_id = 1;
	act->next_id = 1;

	for (int i = 0; i < 96; i++) {
		FsRecord *r = &ws->items[ws->count++];
		r->id = ws->next_id++;
		snprintf(r->name, sizeof r->name, "%s-%s-%02u",
			NOUN_A[rng_next() % 12], NOUN_B[rng_next() % 10], (unsigned)(1 + rng_next() % 40));
		r->category = (FsCategory)(rng_next() % FS_CAT_COUNT);
		snprintf(r->region, sizeof r->region, "%s", REGION_NAMES[rng_next() % 4]);
		uint32_t roll = rng_next() % 100;
		r->status = roll < 74 ? WS_HEALTHY : roll < 86 ? WS_DEGRADED : roll < 94 ? WS_SYNCING : WS_OFFLINE;
		r->progress = r->status == WS_SYNCING ? (int)(rng_next() % 100) : 100;
		r->load = (int)(rng_next() % 100);
		r->selected = false;
	}

	fs_activity_push(act, ACT_INFO, "system", "FORMA STUDIO session started");
	fs_activity_push(act, ACT_OK, "workspace", "workspace seeded with %d records", ws->count);
}

void fs_activity_push(FsActivity *act, FsSeverity sev, const char *source, const char *fmt, ...)
{
	FsEntry *e = &act->entries[act->head];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(e->message, sizeof e->message, fmt, ap);
	va_end(ap);
	e->id = act->next_id++;
	e->severity = sev;
	snprintf(e->source, sizeof e->source, "%s", source);
	e->at = time(NULL);
	act->head = (act->head + 1) % 256;
	if (act->count < 256) act->count++;
}

const char *fs_time_ago(time_t at)
{
	static char buf[16];
	long delta = (long)(time(NULL) - at);
	if (delta < 0) delta = 0;
	if (delta < 60) snprintf(buf, sizeof buf, "%lds", delta);
	else if (delta < 3600) snprintf(buf, sizeof buf, "%ldm", delta / 60);
	else snprintf(buf, sizeof buf, "%ldh", delta / 3600);
	return buf;
}
