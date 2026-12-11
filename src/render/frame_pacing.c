#include "s9wm/render/frame_pacing.h"
#include "s9wm/common/server.h"
#include "s9wm/config/parse.h"
#include "s9wm/ext-protocol/tearing.h"
#include "s9wm/manage/monitor.h"

#include <scenefx/types/wlr_scene.h>
#include <stdlib.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_output.h>
#include <wlr/util/log.h>

#define NS_PER_MS 1000000LL
#define MIN_DEFER_NS (300 * 1000LL)
/* The budget is learned from outcomes, because GPU timer queries are not
 * reliable on every driver (NVIDIA reports them disjoint): start safe,
 * tighten slowly while frames make their vblank, back off at once on a
 * miss. A miss costs one frame of latency, the same as not deferring. */
#define RENDER_FLOOR_NS (1500 * 1000LL) /* over the CPU cost */
#define CURSOR_START_NS (1500 * 1000LL)
#define CURSOR_FLOOR_NS (500 * 1000LL)
/* Additive increase on a miss, slow additive decrease while on time. With
 * these the budget settles where about 1 deferred frame in 400 misses
 * (measured live: a 1 ms backoff against a 25 us / 120-frame recovery
 * ratcheted both budgets up to a whole refresh within minutes). */
#define TIGHTEN_NS (25 * 1000LL)
#define TIGHTEN_EVERY 40
#define BACKOFF_NS (250 * 1000LL)
/* A budget near a whole refresh defers nothing; keep room to work. */
#define BUDGET_CAP_FRACTION 3 / 4
#define TEARING_RETEST_NS (5000 * NS_PER_MS)

void handle_output_frame(struct wl_listener *listener, void *data);
bool output_frame_is_cursor_only(struct wlr_scene_output *scene_output);

struct frame_pacer {
	Monitor *m;
	struct wl_listener present;
	struct wl_event_source *timer_source;
	int timer_fd;

	bool armed, in_deferred_call;
	int64_t last_vblank_ns;
	int64_t refresh_ns;

	int64_t cpu_start_ns;
	int64_t cpu_recent_max_ns; /* decays */

	/* per kind: learned budget, and the deadline in flight */
	struct pace {
		int64_t budget_ns;
		uint32_t hits;
	} pace[2];
	enum frame_kind deferred_kind;
	bool deadline_pending;
	enum frame_kind deadline_kind;
	int64_t deadline_vblank_ns;

	int tearing_ok;
	int64_t tearing_retest_ns;

	struct {
		uint64_t rendered, cursor_only, skipped, scanout, tearing, deferred,
			missed, failed;
		int64_t cpu_ns_sum, cpu_ns_max;
		int64_t since_ns;
	} st;
};

static int64_t now_ns(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static int64_t ts_ns(const struct timespec *t) {
	return (int64_t)t->tv_sec * 1000000000LL + t->tv_nsec;
}

static void stats_clear(struct frame_pacer *p) {
	memset(&p->st, 0, sizeof(p->st));
	p->st.since_ns = now_ns();
}

static int64_t floor_ns(struct frame_pacer *p, enum frame_kind k) {
	return k == FRAME_CURSOR_ONLY ? CURSOR_FLOOR_NS
								  : p->cpu_recent_max_ns + RENDER_FLOOR_NS;
}

static int64_t budget_ns(struct frame_pacer *p, enum frame_kind k) {
	struct pace *pc = &p->pace[k];
	if (pc->budget_ns <= 0)
		pc->budget_ns = k == FRAME_CURSOR_ONLY ? CURSOR_START_NS
											   : p->refresh_ns / 2;
	if (pc->budget_ns < floor_ns(p, k))
		pc->budget_ns = floor_ns(p, k);
	return pc->budget_ns;
}

static void outcome(struct frame_pacer *p, enum frame_kind k, bool missed) {
	struct pace *pc = &p->pace[k];
	if (missed) {
		p->st.missed++;
		pc->hits = 0;
		pc->budget_ns += BACKOFF_NS;
		if (p->refresh_ns > 0 &&
			pc->budget_ns > p->refresh_ns * BUDGET_CAP_FRACTION)
			pc->budget_ns = p->refresh_ns * BUDGET_CAP_FRACTION;
	} else if (++pc->hits % TIGHTEN_EVERY == 0) {
		pc->budget_ns -= TIGHTEN_NS;
		budget_ns(p, k); /* clamp to the floor */
	}
}

static void handle_present(struct wl_listener *listener, void *data) {
	struct frame_pacer *p = wl_container_of(listener, p, present);
	struct wlr_output_event_present *ev = data;
	if (!ev->presented)
		return;

	int64_t when = ts_ns(&ev->when);
	if (when > 0)
		p->last_vblank_ns = when;
	if (ev->refresh > 0)
		p->refresh_ns = ev->refresh;
	else if (ev->output->refresh > 0) /* mHz, when the driver gives none */
		p->refresh_ns = 1000000000000LL / ev->output->refresh;

	if (p->deadline_pending) {
		p->deadline_pending = false;
		outcome(p, p->deadline_kind,
				p->refresh_ns > 0 &&
					when > p->deadline_vblank_ns + p->refresh_ns / 2);
	}
}

static int handle_timer(int fd, uint32_t mask, void *data) {
	struct frame_pacer *p = data;
	uint64_t expirations;
	if (read(fd, &expirations, sizeof(expirations)) < 0) {
		/* EAGAIN: disarmed meanwhile */
	}
	if (!p->armed)
		return 0;
	p->armed = false;
	p->in_deferred_call = true;
	handle_output_frame(&p->m->frame, NULL);
	p->in_deferred_call = false;
	return 0;
}

void frame_pacing_attach(Monitor *m) {
	struct frame_pacer *p = calloc(1, sizeof(*p));
	if (!p)
		return;
	p->m = m;
	p->tearing_ok = -1;
	p->timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
	if (p->timer_fd >= 0)
		p->timer_source = wl_event_loop_add_fd(
			server.event_loop, p->timer_fd, WL_EVENT_READABLE, handle_timer, p);
	p->present.notify = handle_present;
	wl_signal_add(&m->wlr_output->events.present, &p->present);
	stats_clear(p);
	m->pacer = p;
}

void frame_pacing_detach(Monitor *m) {
	struct frame_pacer *p = m->pacer;
	if (!p)
		return;
	wl_list_remove(&p->present.link);
	if (p->timer_source)
		wl_event_source_remove(p->timer_source);
	if (p->timer_fd >= 0)
		close(p->timer_fd);
	free(p);
	m->pacer = NULL;
}

bool frame_pacing_defer(Monitor *m) {
	struct frame_pacer *p = m->pacer;
	if (!p || config.render_delay == 0 || p->timer_fd < 0)
		return false;
	if (p->in_deferred_call)
		return false;
	if (p->armed)
		return true; /* already waiting for the right moment */

	if (p->refresh_ns <= 0 || p->last_vblank_ns <= 0 || m->is_vrr_enabling)
		return false;
	if (!wlr_scene_output_needs_frame(m->scene_output) ||
		m->pending.committed != 0)
		return false;
	if (check_tearing_frame_allow(m))
		return false;

	int64_t now = now_ns();
	int64_t since = now - p->last_vblank_ns;
	if (since < 0 || since > 200 * NS_PER_MS)
		return false; /* stale timing (idle, DPMS): don't guess */

	int64_t next_vblank =
		p->last_vblank_ns + (since / p->refresh_ns + 1) * p->refresh_ns;

	enum frame_kind kind = output_frame_is_cursor_only(m->scene_output)
							   ? FRAME_CURSOR_ONLY
							   : FRAME_RENDERED;
	int64_t budget = kind == FRAME_RENDERED && config.render_delay > 0
						 ? (int64_t)config.render_delay * NS_PER_MS
						 : budget_ns(p, kind);

	int64_t deadline = next_vblank - budget;
	if (deadline - now < MIN_DEFER_NS)
		return false;

	struct itimerspec its = {
		.it_value = {.tv_sec = deadline / 1000000000LL,
					 .tv_nsec = deadline % 1000000000LL},
	};
	if (timerfd_settime(p->timer_fd, TFD_TIMER_ABSTIME, &its, NULL) < 0)
		return false;
	p->armed = true;
	p->deferred_kind = kind;
	p->deadline_vblank_ns = next_vblank;
	p->st.deferred++;
	return true;
}

int64_t frame_pacing_next_render_ns(Monitor *m) {
	struct frame_pacer *p = m->pacer;
	if (!p || p->refresh_ns <= 0 || p->last_vblank_ns <= 0 ||
		m->is_vrr_enabling || m->last_tearing)
		return 0;
	int64_t now = now_ns();
	int64_t since = now - p->last_vblank_ns;
	if (since < 0 || since > 200 * NS_PER_MS)
		return 0;
	/* the vblank this frame is shown at, then the next frame is drawn one
	 * refresh later, a budget before its vblank (right after the vblank
	 * without pacing) */
	int64_t shown = p->last_vblank_ns + (since / p->refresh_ns + 1) * p->refresh_ns;
	int64_t budget = config.render_delay == 0 ? p->refresh_ns
					 : config.render_delay > 0
						 ? (int64_t)config.render_delay * NS_PER_MS
						 : budget_ns(p, FRAME_RENDERED);
	return shown + p->refresh_ns - budget;
}

void frame_pacing_begin_render(Monitor *m,
							   struct wlr_scene_output_state_options *opts) {
	struct frame_pacer *p = m->pacer;
	if (!p)
		return;
	p->cpu_start_ns = now_ns();
}

void frame_pacing_end(Monitor *m, enum frame_kind kind, bool committed,
					  bool scanout, bool tearing) {
	struct frame_pacer *p = m->pacer;
	if (!p)
		return;

	if (!committed) {
		p->st.failed++;
		return;
	}

	/* Judge the deadline only for what was planned: a frame deferred as
	 * cursor-only may have picked up damage meanwhile, and then it rendered
	 * on a cursor budget, which is not a fair miss. */
	if (p->in_deferred_call && kind == p->deferred_kind) {
		p->deadline_pending = true;
		p->deadline_kind = kind;
	}

	if (kind == FRAME_CURSOR_ONLY) {
		p->st.cursor_only++;
		return;
	}

	p->st.rendered++;
	if (scanout)
		p->st.scanout++;
	if (tearing)
		p->st.tearing++;

	int64_t cpu = now_ns() - p->cpu_start_ns;
	p->st.cpu_ns_sum += cpu;
	if (cpu > p->st.cpu_ns_max)
		p->st.cpu_ns_max = cpu;
	/* Recent worst, decaying ~3% a frame. A one-off stall (first frame of
	 * a new window, a shader compile) would miss vblank deferred or not, so
	 * it must not switch pacing off for long: cap it at half a refresh. */
	p->cpu_recent_max_ns -= p->cpu_recent_max_ns / 32;
	if (p->refresh_ns > 0 && cpu > p->refresh_ns / 2)
		cpu = p->refresh_ns / 2;
	if (cpu > p->cpu_recent_max_ns)
		p->cpu_recent_max_ns = cpu;
}

void frame_pacing_skipped(Monitor *m) {
	if (m->pacer)
		m->pacer->st.skipped++;
}

int frame_pacing_tearing_known(Monitor *m) {
	struct frame_pacer *p = m->pacer;
	if (!p)
		return -1;
	if (p->tearing_ok == 0 && now_ns() >= p->tearing_retest_ns)
		p->tearing_ok = -1;
	return p->tearing_ok;
}

void frame_pacing_tearing_result(Monitor *m, bool works) {
	struct frame_pacer *p = m->pacer;
	if (!p)
		return;
	p->tearing_ok = works ? 1 : 0;
	if (!works)
		p->tearing_retest_ns = now_ns() + TEARING_RETEST_NS;
}

cJSON *frame_pacing_stats_json(Monitor *m) {
	struct frame_pacer *p = m->pacer;
	cJSON *o = cJSON_CreateObject();
	cJSON_AddStringToObject(o, "name", m->wlr_output->name);
	if (!p)
		return o;
	double secs = (now_ns() - p->st.since_ns) / 1e9;
	cJSON_AddNumberToObject(o, "seconds", secs);
	cJSON_AddNumberToObject(o, "refresh_hz",
							p->refresh_ns ? 1e9 / p->refresh_ns : 0);
	cJSON_AddNumberToObject(o, "rendered", p->st.rendered);
	cJSON_AddNumberToObject(o, "cursor_only", p->st.cursor_only);
	cJSON_AddNumberToObject(o, "skipped", p->st.skipped);
	cJSON_AddNumberToObject(o, "direct_scanout", p->st.scanout);
	cJSON_AddNumberToObject(o, "tearing", p->st.tearing);
	cJSON_AddNumberToObject(o, "deferred", p->st.deferred);
	cJSON_AddNumberToObject(o, "missed_deadline", p->st.missed);
	cJSON_AddNumberToObject(o, "failed", p->st.failed);
	cJSON_AddNumberToObject(
		o, "cpu_ms_avg",
		p->st.rendered ? p->st.cpu_ns_sum / 1e6 / p->st.rendered : 0);
	cJSON_AddNumberToObject(o, "cpu_ms_max", p->st.cpu_ns_max / 1e6);
	cJSON_AddNumberToObject(o, "render_budget_ms",
							p->refresh_ns ? budget_ns(p, FRAME_RENDERED) / 1e6 : 0);
	cJSON_AddNumberToObject(o, "cursor_budget_ms",
							p->refresh_ns ? budget_ns(p, FRAME_CURSOR_ONLY) / 1e6
										  : 0);
	cJSON_AddStringToObject(o, "tearing_supported",
							p->tearing_ok < 0	? "untested"
							: p->tearing_ok ? "yes"
											: "no");
	return o;
}

void frame_pacing_stats_reset(void) {
	Monitor *m;
	wl_list_for_each(m, &server.monitors, link) {
		if (m->pacer)
			stats_clear(m->pacer);
	}
}
